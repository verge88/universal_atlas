#include "atlas/body_gpu.hpp"
#include "atlas/universe.hpp"
#include "atlas/light_uniforms.hpp"
#include "atlas/stellar_surface.hpp"
#include "rlgl.h"
#include <algorithm>
namespace ua {
namespace {
constexpr const char* fs=R"GLSL(#version 330 core
uniform sampler2D texture0,nightMap,cloudMap;
uniform vec2 viewport;
uniform vec3 center,axisRight,axisUp,axisForward,sun;
uniform float spin,emissive,airHeight,airScale,airDensity,nightOn,cloudOn,ringOn;
uniform vec3 ringNormal;
uniform vec3 airTint;
uniform vec3 magneticAxis;
uniform float auroraStrength,auroraOval,auroraTime,auroraHeight;
uniform float solarFlux,lightGain;
uniform vec3 extraDir[4],extraRgb[4];
out vec4 finalColor;
vec2 uvMap(vec3 p){return vec2(fract(.5-atan(p.z,p.x)/6.283185307+spin),.5-asin(clamp(p.y,-1.,1.))/3.141592654);}
vec3 illumination(vec3 n,float shadow){
 vec3 l=vec3(solarFlux*max(0.,dot(n,sun))*shadow);
 for(int i=0;i<4;i++)l+=extraRgb[i]*max(0.,dot(n,extraDir[i]));
 return l;
}
vec3 display(vec3 linear){return pow(clamp(1.-exp(-max(linear,vec3(0.))*1.6),0.,1.),vec3(1./2.2));}
vec3 auroraEmission(vec3 p){
 float r=length(p);
 vec3 n=p/max(r,.001);
 float latitude=acos(clamp(abs(dot(n,magneticAxis)),0.,1.));
 float oval=(latitude-auroraOval)/.048;
 vec3 bx=normalize(cross(magneticAxis,vec3(0,0,1)));
 vec3 by=cross(magneticAxis,bx);
 float az=atan(dot(n,by),dot(n,bx));
 float curtain=.55+.25*sin(az*19.+auroraTime*.7)+.20*sin(az*43.-auroraTime*.4+sin(az*7.)*2.);
 float height=clamp((r-1.)/max(auroraHeight,.001),0.,1.);
 float vertical=smoothstep(0.,.16,height)*(1.-smoothstep(.4,1.,height));
 float night=1.-smoothstep(-.25,.25,dot(n,sun));
 return mix(vec3(.08,1.,.36),vec3(.65,.16,.85),height)*exp(-oval*oval)*vertical*curtain*(.16+.84*night);
}
float ringOpacity(float r){
 float km=r*58232.;
 if(km<74658.||km>140220.)return 0.;
 float bands=.85+.10*sin(km*.032)+.05*sin(km*.091);
 if(km<92000.)return .27*bands;
 if(km<117580.)return .89*bands;
 if(km<122170.)return .055*bands;
 if(km<136775.)return .66*bands;
 if(km>139900.)return .3*bands;
 return .02;
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 ray=normalize(vec3(uv*1.1547005,1.));
 float b=dot(ray,center);
 vec3 closest=ray*b-center;
 float impact2=dot(closest,closest),h=1.-impact2,outer=1.+airHeight,ha=outer*outer-impact2;
 float auroraOuter=1.+auroraHeight,hm=auroraOuter*auroraOuter-impact2;
 if(b<=0.||(ha<0.&&ringOn<.5&&(auroraStrength<=0.||hm<0.)))discard;
 bool solid=h>=0.;
 float t=solid?b-sqrt(max(0.,h)):b+sqrt(max(0.,ha));
 if(t<=0.&&ringOn<.5)discard;
 vec3 color=vec3(0.);float alpha=0.;
 if(solid){
  vec3 n=normalize(ray*t-center),p=axisRight*n.x+axisUp*n.y+axisForward*n.z;
  vec3 texPoint=p;
  if(ringOn>.5){vec3 x=normalize(cross(ringNormal,vec3(0,0,1)));texPoint=vec3(dot(p,x),dot(p,ringNormal),p.z);}
  vec2 tex=uvMap(texPoint);
  vec3 base=texture(texture0,tex).rgb;
  float day=max(0.,dot(p,sun)),shadow=1.;
  if(ringOn>.5){float k=dot(sun,ringNormal);if(abs(k)>1e-5){float rs=-dot(p,ringNormal)/k;if(rs>0.)shadow=1.-ringOpacity(length(p+sun*rs))*.85;}}
  color=pow(base,vec3(2.2))*illumination(p,shadow);
  if(nightOn>.5)color+=pow(texture(nightMap,tex).rgb,vec3(2.2))*(1.-smoothstep(-.15,.10,dot(p,sun)))*.008;
  if(cloudOn>.5){
   float hc=1.002*1.002-impact2;
   vec3 z=normalize(ray*(b-sqrt(max(0.,hc)))-center);
   vec3 cp=axisRight*z.x+axisUp*z.y+axisForward*z.z;
   float mask=texture(cloudMap,uvMap(cp)).r*.9;
   color=mix(color,vec3(.88,.92,1.)*illumination(cp,1.),mask);
  }
  if(emissive>.5)color=pow(base,vec3(2.2))*4.*(.65+.35*sqrt(max(0.,-dot(ray,n))));
  alpha=1.;
 }
 if(airDensity>0.&&ha>=0.&&t>0.){
  float a=max(0.,b-sqrt(max(0.,ha))),len=max(0.,t-a),optical=0.,lit=0.;
  float mu=dot(axisRight*ray.x+axisUp*ray.y+axisForward*ray.z,sun);
  for(int i=0;i<8;i++){
   vec3 z=ray*(a+(float(i)+.5)*len/8.)-center;
   float dens=exp(-max(0.,length(z)-1.)/max(airScale,1e-6))*len/(8.*sqrt(max(airScale,1e-6)));
   vec3 n=normalize(axisRight*z.x+axisUp*z.y+axisForward*z.z);
   optical+=dens;lit+=dens*smoothstep(-.13,.15,dot(n,sun));
  }
  float opacity=1.-exp(-optical*airDensity);
  vec3 scatter=airTint*solarFlux*(.015+.985*lit/max(optical,1e-6))*(.7+.3*mu*mu);
  if(solid)color=mix(color,scatter,opacity);
  else{color=scatter;alpha=opacity;}
 }
 if(auroraStrength>0.&&hm>=0.){
  float lo=max(0.,b-sqrt(hm)),hi=solid?t:b+sqrt(hm);
  float ds=max(0.,hi-lo)/6.;
  vec3 emission=vec3(0.);
  for(int i=0;i<6;i++){
   vec3 z=ray*(lo+(float(i)+.5)*ds)-center;
   vec3 p=axisRight*z.x+axisUp*z.y+axisForward*z.z;
   emission+=auroraEmission(p)*ds/max(auroraHeight,.001);
  }
  emission*=auroraStrength*.20;
  // Off-limb glow uses straight alpha to retain faint emissions.
  float glow=clamp(max(emission.r,max(emission.g,emission.b)),0.,.8);
  if(solid)color+=emission;
  else if(glow>0.){
   float combined=alpha+glow*(1.-alpha);
   color=(color*alpha+emission)/max(combined,.0001);alpha=combined;
  }
 }
 if(ringOn>.5){
  vec3 rayE=axisRight*ray.x+axisUp*ray.y+axisForward*ray.z;
  vec3 centerE=axisRight*center.x+axisUp*center.y+axisForward*center.z;
  float k=dot(rayE,ringNormal);
  if(abs(k)>1e-6){
   float rt=dot(centerE,ringNormal)/k;
   if(rt>0.&&(!solid||rt<t)){
    vec3 rp=rayE*rt-centerE;
    float op=ringOpacity(length(rp));
    float ra=1.-pow(max(0.,1.-op),1./max(.06,abs(k)));
    float ps=dot(rp,sun),blocked=(ps<0.&&dot(rp,rp)-ps*ps<1.)?0.:1.;
    vec3 ringColor=vec3(.77,.69,.55)*solarFlux*blocked*(.25+.75*sqrt(abs(dot(sun,ringNormal))));
    for(int i=0;i<4;i++)ringColor+=extraRgb[i]*abs(dot(extraDir[i],ringNormal))*.5;
    float combined=ra+alpha*(1.-ra);
    color=(ringColor*ra+color*alpha*(1.-ra))/max(combined,1e-6);alpha=combined;
   }
  }
 }
 if(alpha<.001)discard;
 // Optical shells may be translucent; every solid surface intersection is opaque.
 finalColor=vec4(display(color*lightGain),solid?1.:clamp(alpha,0.,1.));
}
)GLSL";
struct OrbitalAir {Vec tint;double scaleHeight,thickness,density;};
// Approximate scale heights in planetary radii; artistic optical parameters.
constexpr OrbitalAir airProfiles[]={
 {{},0,0,0},{{},0,0,0},
 {{1.,.79,.43},.00263,.018,3.8},
 {{.19,.43,1.},.00133,.016,2.1},
 {{.95,.44,.22},.00319,.025,.7},
 {{.67,.73,.85},.00038,.008,1.3},
 {{.92,.76,.49},.00099,.012,1.8},
 {{.32,.82,.91},.00109,.014,1.4},
 {{.27,.52,1.},.00081,.012,1.6},{{},0,0,0},{{},0,0,0},{{},0,0,0},{{},0,0,0},{{},0,0,0},{{},0,0,0}
};
constexpr const char* names[]={"sun","mercury","venus_atmosphere","earth_daymap","mars","jupiter","saturn","uranus","neptune","moon","io","europa","ganymede","callisto","enceladus"};

void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,name),a,SHADER_UNIFORM_VEC3);}
void scalar(Shader s,const char* name,double x){float v=float(x);SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_FLOAT);}
}
BodyGpu::~BodyGpu(){if(night_.id)UnloadTexture(night_);if(cloudMap_.id)UnloadTexture(cloudMap_);for(auto t:maps_)if(t.id)UnloadTexture(t);if(shader_.id)UnloadShader(shader_);}
bool BodyGpu::draw(int id,Vec position,double radius,const Camera& cam,int w,int h,double jd,bool world){
 if(id<0||id>=int(maps_.size())||shaderFailed_||radius<=0)return false;
 Vec delta=position-cam.position,f=cam.forward(),r=cam.right(),u=cam.up();
 Vec c{delta.dot(r),delta.dot(u),delta.dot(f)};
 if(c.length()<=radius)return false;
 const auto air=atmosphere_?airProfiles[id]:OrbitalAir{};
 auto magnetic=planetMagnetosphere(id);
 double distanceAu=position.length()*(world?pcAu:1.);
 double wind=solarWindActivity(distanceAu,plasmaTime_,plasmaActivity_);
 double auroraStrength=atmosphere_&&aurora_?magnetic.strength*wind:0.;
 double auroraHeight=auroraStrength>0.?std::max(air.thickness,.025):0.;
 auto bounds=bodyBounds(c,radius*(id==6?2.42:1+std::max(air.thickness,auroraHeight)),w,h);if(!bounds)return false;
 if(!attempted_[id]){
  attempted_[id]=true;
  auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/(std::string(names[id])+".jpg");
  if(std::filesystem::exists(path)){maps_[id]=LoadTexture(path.string().c_str());if(maps_[id].id){GenTextureMipmaps(&maps_[id]);SetTextureFilter(maps_[id],TEXTURE_FILTER_TRILINEAR);SetTextureWrap(maps_[id],TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Planet map loaded: %s (%dx%d)",names[id],maps_[id].width,maps_[id].height);}}
  if(!maps_[id].id)TraceLog(LOG_WARNING,"Planet map missing: %s",names[id]);
 }
 auto t=maps_[id];if(!t.id)return false;
 if(id==3&&!earthExtrasAttempted_){earthExtrasAttempted_=true;auto load=[](const char* name){auto p=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/name;Texture2D t{};if(std::filesystem::exists(p)){t=LoadTexture(p.string().c_str());if(t.id){GenTextureMipmaps(&t);SetTextureFilter(t,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(t,TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Earth layer loaded: %s",name);}}return t;};night_=load("earth_nightmap.jpg");cloudMap_=load("earth_clouds.jpg");}
 if(!shader_.id){shader_=LoadShaderFromMemory(nullptr,fs);if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};shaderFailed_=true;TraceLog(LOG_WARNING,"Globe shader unavailable; using body markers");return false;}}
 auto axis=[&](Vec p){return world?worldToEcliptic(p).unit():p.unit();};
 vec(shader_,"center",c/radius);vec(shader_,"axisRight",axis(r));vec(shader_,"axisUp",axis(u));vec(shader_,"axisForward",axis(f));vec(shader_,"sun",axis(position*-1));
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};
 SetShaderValue(shader_,GetShaderLocation(shader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 vec(shader_,"magneticAxis",magnetic.axis);scalar(shader_,"auroraStrength",auroraStrength);
 scalar(shader_,"auroraOval",magnetic.oval);scalar(shader_,"auroraTime",plasmaTime_);scalar(shader_,"auroraHeight",auroraHeight);
 scalar(shader_,"airHeight",air.thickness);scalar(shader_,"airScale",air.scaleHeight);scalar(shader_,"airDensity",air.density);vec(shader_,"airTint",air.tint);
 static const std::vector<StellarEmitter> empty;
 auto lights=solarLighting(id,jd,reflected_,adapt_,emitters_?*emitters_:empty);
 setLightUniforms(shader_,lights,exposure_);
 scalar(shader_,"spin",bodySpin(id,jd));scalar(shader_,"emissive",id==0?1:0);
 // Constant approximate Saturn pole in ecliptic coordinates (no IAU precession).
 vec(shader_,"ringNormal",Vec{std::sin(26.73*pi/180),std::cos(26.73*pi/180),0});
 scalar(shader_,"ringOn",id==6?1:0);
 scalar(shader_,"nightOn",id==3&&night_.id?1:0);
 scalar(shader_,"cloudOn",id==3&&clouds_&&cloudMap_.id?1:0);
 BeginShaderMode(shader_);
 if(id==3&&night_.id)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"nightMap"),night_);
 if(id==3&&cloudMap_.id)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"cloudMap"),cloudMap_);
 DrawTexturePro(t,{0,0,float(t.width),float(t.height)},{float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},{0,0},0,WHITE);
 EndShaderMode();return true;
}
}
