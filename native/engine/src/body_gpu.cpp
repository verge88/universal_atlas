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
uniform int bodyId,planetQuality,airSamples,cloudSamples;
uniform float weatherTime;
uniform vec3 extraDir[4],extraRgb[4];
out vec4 finalColor;
const float PI=3.141592654;
vec2 uvMap(vec3 p){return vec2(.5-atan(p.z,p.x)/(2.*PI)+spin,.5-asin(clamp(p.y,-1.,1.))/PI);}
vec3 localVector(vec3 v){return axisRight*v.x+axisUp*v.y+axisForward*v.z;}
vec3 spinPoint(vec3 n){
 float a=spin*2.*PI,c=cos(a),s=sin(a);return vec3(c*n.x+s*n.z,n.y,-s*n.x+c*n.z);
}
bool gasBody(){return bodyId==2||(bodyId>=5&&bodyId<=8);}
float hashP(vec3 p){
 uvec3 k=uvec3(ivec3(floor(p)));uint h=k.x*73856093u^k.y*19349663u^k.z*83492791u;
 h=(h^(h>>16u))*0x7feb352du;h=(h^(h>>15u))*0x846ca68bu;return float(h^(h>>16u))/4294967295.;
}
float noiseP(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hashP(i),hashP(i+vec3(1,0,0)),f.x),mix(hashP(i+vec3(0,1,0)),hashP(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(hashP(i+vec3(0,0,1)),hashP(i+vec3(1,0,1)),f.x),mix(hashP(i+vec3(0,1,1)),hashP(i+vec3(1,1,1)),f.x),f.y),f.z);
}
vec3 jetFlow(vec3 p){
 // Small latitude-dependent shear, bounded over long animation sessions.
 float lat=asin(clamp(p.y,-1.,1.));
 float a=.035*sin(lat*18.+weatherTime*.085)+.012*sin(lat*43.-weatherTime*.13);
 float c=cos(a),s=sin(a);return vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
}
vec3 mapPoint(vec3 p){
 if(ringOn>.5){
  vec3 x=normalize(cross(ringNormal,vec3(0,0,1))),z=cross(x,ringNormal);
  p=vec3(dot(p,x),dot(p,ringNormal),dot(p,z));
 }
 return gasBody()?jetFlow(p):p;
}
vec2 uvDelta(vec2 a,vec2 b){vec2 d=a-b;d.x-=floor(d.x+.5);return d;}
vec3 normalDelta(vec3 ray,vec3 n,vec3 dray,float t){
 return t*(dray-ray*dot(n,dray)/min(-1e-5,dot(n,ray)));
}
float detailWeight(float res,float f){return smoothstep(1.6,4.,res/f);}
float surfaceDetail(vec3 p,float resolution){
 float sum=0.,freq=48.;
 int levels=planetQuality==0?2:planetQuality==1?4:7;
 for(int k=0;k<7;k++){
  if(k>=levels)break;
  float weight=detailWeight(resolution,freq);if(weight<=0.)break;
  vec3 q=p*freq+vec3(float(bodyId)*7.3,float(k)*11.3,3.);
  sum+=(noiseP(q)-.5)*weight*(.22/(1.+.22*float(k)));
  freq*=2.;
 }
 return sum;
}
float cloudCoverage(vec3 p,float resolution){
 // Advect the observation map gently; extra structure is synthetic, not weather data.
 float a=.012*sin(p.y*11.+weatherTime*.10)+weatherTime*.0012;
 float c=cos(a),s=sin(a);vec3 q=vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
 vec2 uv=uvMap(q);
 float lod=max(0.,log2(float(textureSize(cloudMap,0).x)/max(1.,resolution*5.)));
 float map=textureLod(cloudMap,uv,lod).r;
 float detail=surfaceDetail(spinPoint(q),resolution);
 return smoothstep(.12,.78,map+detail*.55);
}
float cloudShadow(vec3 p,float resolution){
 float b=dot(p,sun);float h=b*b+1.009*1.009-dot(p,p);
 if(b<=0.||h<=0.)return 1.;
 vec3 at=normalize(p+sun*(-b+sqrt(h)));
 return 1.-.52*cloudCoverage(at,resolution);
}
vec3 srgbLinear(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(vec3(.04045),c));}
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
float ringOpacity(float r,float footprint){
 float km=r*58232.;
 if(km<74658.||km>140220.)return 0.;
 float bands=.85+.10*sin(km*.032)*(1.-smoothstep(.5,3.,footprint*58232.*.032))+.05*sin(km*.091)*(1.-smoothstep(.5,3.,footprint*58232.*.091));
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
 float hc=1.014*1.014-impact2;
 if(b<=0.||(ha<0.&&ringOn<.5&&(auroraStrength<=0.||hm<0.)&&(cloudOn<.5||hc<0.)))discard;
 bool solid=h>=0.;
 float t=solid?b-sqrt(max(0.,h)):b+sqrt(max(0.,ha));
 if(t<=0.&&ringOn<.5)discard;
 float focal=viewport.y/1.1547005;
 float resolution=focal/max(.001,b-1.);
 vec3 color=vec3(0.);float alpha=0.;
 if(solid){
  vec3 n=normalize(ray*t-center),p=axisRight*n.x+axisUp*n.y+axisForward*n.z;
  vec3 texPoint=mapPoint(p);
  vec2 tex=uvMap(texPoint);
  float inv=ray.z/focal;
  vec3 dx=normalDelta(ray,n,(vec3(1,0,0)-ray*ray.x)*inv,t);
  vec3 dy=normalDelta(ray,n,(vec3(0,1,0)-ray*ray.y)*inv,t);
  resolution=1./max(1e-7,max(length(dx),length(dy)));
  vec2 du=uvDelta(uvMap(mapPoint(normalize(p+localVector(dx)))),tex);
  vec2 dv=uvDelta(uvMap(mapPoint(normalize(p+localVector(dy)))),tex);
  vec3 base=textureGrad(texture0,tex,du,dv).rgb;
  float day=max(0.,dot(p,sun)),shadow=1.;
  if(ringOn>.5){float k=dot(sun,ringNormal);if(abs(k)>1e-5){float rs=-dot(p,ringNormal)/k;if(rs>0.)shadow=1.-ringOpacity(length(p+sun*rs),1./max(resolution,1.))*.85;}}
  if(cloudOn>.5)shadow*=cloudShadow(p,resolution);
  vec3 material=srgbLinear(base);
  vec3 local=spinPoint(texPoint);
  float fine=surfaceDetail(local,resolution);
  // Ocean mask from the color map is conservative; not a calibrated land mask.
  float water=bodyId==3?smoothstep(.04,.18,base.b-max(base.r,base.g))*(1.-smoothstep(.25,.55,base.r)):0.;
  float strength=gasBody()?.65:1.;
  material*=1.+fine*strength*(1.-water*.9);
  vec3 normal=p;
  if(!gasBody()&&bodyId!=0&&planetQuality>0){
   // Analytic local bump detail, no change to physical body radius or terrain.
   vec3 tangent=normalize(cross(abs(p.y)>.95?vec3(1,0,0):vec3(0,1,0),p));
   vec3 bitangent=cross(p,tangent);
   float e=max(.0005,1.5/max(resolution,1.));
   float gx=surfaceDetail(spinPoint(normalize(mapPoint(p+tangent*e))),resolution)-fine;
   float gy=surfaceDetail(spinPoint(normalize(mapPoint(p+bitangent*e))),resolution)-fine;
   normal=normalize(p-.65*(gx*tangent+gy*bitangent)*(1.-water));
  }
  color=material*illumination(normal,shadow);
  if(water>0.){
   vec3 viewDir=-localVector(ray),halfway=normalize(sun+viewDir+vec3(1e-6));
   float nv=max(0.,dot(p,viewDir)),nh=max(0.,dot(p,halfway));
   float fresnel=.02+.98*pow(1.-nv,5.);
   color+=vec3(.85,.94,1.)*solarFlux*shadow*day*water*(.10+fresnel)*pow(nh,85.)*2.;
  }
  if(nightOn>.5)color+=srgbLinear(textureGrad(nightMap,tex,du,dv).rgb)*(1.-smoothstep(-.15,.10,dot(p,sun)))*.018;
  if(emissive>.5)color=pow(base,vec3(2.2))*4.*(.65+.35*sqrt(max(0.,-dot(ray,n))));
  alpha=1.;
 }
 // Integrate an animated cloud shell independently of the solid surface.
 if(cloudOn>.5&&hc>=0.){
  float lo=max(0.,b-sqrt(hc)),hi=solid?t:b+sqrt(hc);
  float ds=max(0.,hi-lo)/float(max(cloudSamples,1));
  vec3 cloudLight=vec3(0.);float trans=1.;
  for(int i=0;i<8;i++){
   if(i>=cloudSamples)break;
   vec3 q=localVector(ray*(lo+(float(i)+.5)*ds)-center);
   float r=length(q),alt=r-1.;
   if(alt<.002||alt>.014)continue;
   vec3 cp=q/r;
   float mask=cloudCoverage(cp,resolution);
   float vertical=smoothstep(.002,.005,alt)*(1.-smoothstep(.009,.014,alt));
   float extinction=1.-exp(-mask*vertical*ds*180.);
   float lit=smoothstep(-.05,.15,dot(cp,sun));
   vec3 litCloud=vec3(.90,.94,1.)*solarFlux*(.045+.955*lit)+illumination(cp,1.)*.22;
   cloudLight+=trans*extinction*litCloud;trans*=1.-extinction;
  }
  float opacity=1.-trans,combined=opacity+alpha*trans;
  color=(cloudLight+color*alpha*trans)/max(combined,1e-6);alpha=combined;
 }
 if(airDensity>0.&&ha>=0.&&t>0.){
  float a=max(0.,b-sqrt(max(0.,ha))),len=max(0.,t-a);
  float mu=dot(localVector(ray),sun);
  float rayleigh=.75*(1.+mu*mu);
  float g=.72,mie=(1.-g*g)/pow(max(.025,1.+g*g-2.*g*mu),1.5);
  vec3 accumulated=vec3(0.);float trans=1.;
  // Integrate density with Beer-Lambert extinction and approximate sun path.
  float ds=len/float(max(airSamples,1));
  for(int i=0;i<24;i++){
   if(i>=airSamples)break;
   vec3 q=localVector(ray*(a+(float(i)+.5)*ds)-center);
   float r=length(q),alt=max(0.,r-1.);
   float scale=max(airScale,1e-6);
   float dens=exp(-alt/scale)*ds/sqrt(scale);
   float aerosol=exp(-alt/(scale*.45))*ds/sqrt(scale);
   vec3 n=q/max(r,.001);
   float lightCos=dot(n,sun);
   float shadow=smoothstep(-sqrt(max(0.,1.-1./(r*r)))-.015,.035,lightCos);
   float sunPath=1./max(.12,lightCos+.18);
   vec3 warm=exp(-vec3(.12,.36,.95)*sunPath*.25);
   vec3 scattering=airTint*rayleigh+vec3(.8,.71,.58)*mie*.075*aerosol/max(dens,1e-7);
   float opacity=1.-exp(-dens*airDensity);
   accumulated+=trans*opacity*scattering*warm*solarFlux*shadow;
   trans*=1.-opacity;
  }
  float opacity=1.-trans,combined=opacity+alpha*trans;
  color=(accumulated+color*alpha*trans)/max(combined,1e-6);alpha=combined;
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
    float footprint=rt/(focal*max(.06,abs(k)));
    float op=ringOpacity(length(rp),footprint);
    float ra=1.-pow(max(0.,1.-op),1./max(.06,abs(k)));
    float ps=dot(rp,sun),blocked=(ps<0.&&dot(rp,rp)-ps*ps<1.)?0.:1.;
    float radial=length(rp);
    float bands=.5+.5*sin(radial*340.)*(1.-smoothstep(.003,.012,footprint));
    float phase=.65+.35*pow(max(0.,dot(rayE,sun)),4.);
    vec3 ringColor=mix(vec3(.60,.54,.45),vec3(.87,.78,.62),bands)*solarFlux*blocked*phase*(.25+.75*sqrt(abs(dot(sun,ringNormal))));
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
BodyGpu::~BodyGpu(){if(night_.id)UnloadTexture(night_);if(cloudMap_.id)UnloadTexture(cloudMap_);for(auto t:maps_)if(t.id)UnloadTexture(t);for(auto t:ultra_)if(t.id)UnloadTexture(t);if(shader_.id)UnloadShader(shader_);}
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
 auto bounds=bodyBounds(c,radius*(id==6?2.42:1+std::max({air.thickness,auroraHeight,id==3&&clouds_?.014:0.})),w,h);if(!bounds)return false;
 if(!attempted_[id]){
  attempted_[id]=true;
  auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/(std::string(names[id])+".jpg");
  if(std::filesystem::exists(path)){maps_[id]=LoadTexture(path.string().c_str());if(maps_[id].id){GenTextureMipmaps(&maps_[id]);SetTextureFilter(maps_[id],TEXTURE_FILTER_TRILINEAR);SetTextureWrap(maps_[id],TEXTURE_WRAP_REPEAT);TraceLog(LOG_INFO,"Planet map loaded: %s (%dx%d)",names[id],maps_[id].width,maps_[id].height);}}
  if(!maps_[id].id)TraceLog(LOG_WARNING,"Planet map missing: %s",names[id]);
 }
 auto t=maps_[id];if(!t.id)return false;
 // Prefer high-resolution maps for nearby planets only. Keep at most two
 // resident to bound memory, and preserve the ordinary map as fallback.
 double projected=h/(2*std::tan(pi/6))*radius/std::max(radius,c.length()-radius);
 if(planetUltraMap(projected,quality_)){
  if(!ultra_[id].id&&!ultraAttempted_[id]){
   ultraAttempted_[id]=true;
   auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/"ultra"/(std::string(names[id])+".jpg");
   if(std::filesystem::exists(path)){
    int count=0,victim=-1;
    for(int k=0;k<int(ultra_.size());++k)if(ultra_[k].id){++count;if(victim<0||ultraUsed_[k]<ultraUsed_[victim])victim=k;}
    if(count>=2&&victim>=0){UnloadTexture(ultra_[victim]);ultra_[victim]={};ultraAttempted_[victim]=false;}
    ultra_[id]=LoadTexture(path.string().c_str());
    if(ultra_[id].id){GenTextureMipmaps(&ultra_[id]);SetTextureFilter(ultra_[id],TEXTURE_FILTER_TRILINEAR);SetTextureWrap(ultra_[id],TEXTURE_WRAP_REPEAT);TraceLog(LOG_INFO,"Ultra planet map: %s (%dx%d)",names[id],ultra_[id].width,ultra_[id].height);}
   }
  }
  if(ultra_[id].id){t=ultra_[id];ultraUsed_[id]=++mapTick_;}
 }
 if(id==3&&!earthExtrasAttempted_){earthExtrasAttempted_=true;auto load=[](const char* name){auto p=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/name;Texture2D t{};if(std::filesystem::exists(p)){t=LoadTexture(p.string().c_str());if(t.id){GenTextureMipmaps(&t);SetTextureFilter(t,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(t,TEXTURE_WRAP_REPEAT);TraceLog(LOG_INFO,"Earth layer loaded: %s",name);}}return t;};night_=load("earth_nightmap.jpg");cloudMap_=load("earth_clouds.jpg");}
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
 auto integer=[&](const char* name,int value){SetShaderValue(shader_,GetShaderLocation(shader_,name),&value,SHADER_UNIFORM_INT);};
 integer("bodyId",id);integer("planetQuality",quality_);integer("airSamples",planetAtmosphereSamples(quality_));integer("cloudSamples",planetCloudSamples(quality_));
 scalar(shader_,"weatherTime",plasmaTime_);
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
