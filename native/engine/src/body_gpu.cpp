#include "atlas/body_gpu.hpp"
#include "atlas/universe.hpp"
#include "rlgl.h"
#include <algorithm>
namespace ua {
namespace {
constexpr const char* fs=R"GLSL(#version 330 core
uniform sampler2D texture0;
uniform vec2 viewport;
uniform vec3 center,axisRight,axisUp,axisForward,sun;
uniform float spin,emissive,airHeight,airScale,airDensity;
uniform vec3 airTint;
out vec4 finalColor;
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 ray=normalize(vec3(uv*1.1547005,1.));
 float b=dot(ray,center);
 vec3 closest=ray*b-center;
 float impact2=dot(closest,closest),h=1.-impact2,outer=1.+airHeight,ha=outer*outer-impact2;
 if(ha<0.||b<=0.)discard;
 bool solid=h>=0.;
 float t=solid?b-sqrt(max(0.,h)):b+sqrt(max(0.,ha));
 if(t<=0.)discard;
 vec3 color=vec3(0.);float alpha=0.;
 if(solid){
  vec3 n=normalize(ray*t-center),p=axisRight*n.x+axisUp*n.y+axisForward*n.z;
  vec2 tex=vec2(fract(.5-atan(p.z,p.x)/6.283185307+spin),.5-asin(clamp(p.y,-1.,1.))/3.141592654);
  vec3 base=texture(texture0,tex).rgb;
  color=base*pow(.025+.975*max(0.,dot(p,sun)),1./2.2);
  if(emissive>.5)color=base*(.65+.35*sqrt(max(0.,-dot(ray,n))));
  alpha=1.;
 }
 if(airDensity>0.){
  float a=max(0.,b-sqrt(max(0.,ha))),len=max(0.,t-a),optical=0.,lit=0.;
  float mu=dot(axisRight*ray.x+axisUp*ray.y+axisForward*ray.z,sun);
  for(int i=0;i<8;i++){
   vec3 z=ray*(a+(float(i)+.5)*len/8.)-center;
   float dens=exp(-max(0.,length(z)-1.)/max(airScale,1e-6))*len/(8.*sqrt(max(airScale,1e-6)));
   vec3 n=normalize(axisRight*z.x+axisUp*z.y+axisForward*z.z);
   optical+=dens;lit+=dens*smoothstep(-.13,.15,dot(n,sun));
  }
  float opacity=1.-exp(-optical*airDensity);
  vec3 scatter=airTint*(.08+.92*lit/max(optical,1e-6))*(.7+.3*mu*mu);
  if(solid)color=mix(color,scatter,opacity);
  else{color=scatter;alpha=opacity;}
 }
 if(alpha<.001)discard;
 finalColor=vec4(color,alpha);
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
 {{.27,.52,1.},.00081,.012,1.6}
};
constexpr const char* names[]={"sun","mercury","venus_atmosphere","earth_daymap","mars","jupiter","saturn","uranus","neptune"};

void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,name),a,SHADER_UNIFORM_VEC3);}
void scalar(Shader s,const char* name,double x){float v=float(x);SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_FLOAT);}
}
BodyGpu::~BodyGpu(){for(auto t:maps_)if(t.id)UnloadTexture(t);if(shader_.id)UnloadShader(shader_);}
bool BodyGpu::draw(int id,Vec position,double radius,const Camera& cam,int w,int h,double jd,bool world){
 if(id<0||id>=int(maps_.size())||shaderFailed_||radius<=0)return false;
 Vec delta=position-cam.position,f=cam.forward(),r=cam.right(),u=cam.up();
 Vec c{delta.dot(r),delta.dot(u),delta.dot(f)};
 if(c.length()<=radius)return false;
 const auto air=atmosphere_?airProfiles[id]:OrbitalAir{};
 auto bounds=bodyBounds(c,radius*(1+air.thickness),w,h);if(!bounds)return false;
 if(!attempted_[id]){
  attempted_[id]=true;
  auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/(std::string(names[id])+".jpg");
  if(std::filesystem::exists(path)){maps_[id]=LoadTexture(path.string().c_str());if(maps_[id].id){GenTextureMipmaps(&maps_[id]);SetTextureFilter(maps_[id],TEXTURE_FILTER_TRILINEAR);SetTextureWrap(maps_[id],TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Planet map loaded: %s (%dx%d)",names[id],maps_[id].width,maps_[id].height);}}
  if(!maps_[id].id)TraceLog(LOG_WARNING,"Planet map missing: %s",names[id]);
 }
 auto t=maps_[id];if(!t.id)return false;
 if(!shader_.id){shader_=LoadShaderFromMemory(nullptr,fs);if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};shaderFailed_=true;TraceLog(LOG_WARNING,"Globe shader unavailable; using body markers");return false;}}
 auto axis=[&](Vec p){return world?worldToEcliptic(p).unit():p.unit();};
 vec(shader_,"center",c/radius);vec(shader_,"axisRight",axis(r));vec(shader_,"axisUp",axis(u));vec(shader_,"axisForward",axis(f));vec(shader_,"sun",axis(position*-1));
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};
 SetShaderValue(shader_,GetShaderLocation(shader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 scalar(shader_,"airHeight",air.thickness);scalar(shader_,"airScale",air.scaleHeight);scalar(shader_,"airDensity",air.density);vec(shader_,"airTint",air.tint);
 scalar(shader_,"spin",bodySpin(id,jd));scalar(shader_,"emissive",id==0?1:0);
 BeginShaderMode(shader_);
 DrawTexturePro(t,{0,0,float(t.width),float(t.height)},{float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},{0,0},0,WHITE);
 EndShaderMode();return true;
}
}
