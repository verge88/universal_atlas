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
uniform float spin,emissive;
out vec4 finalColor;
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 ray=normalize(vec3(uv*1.1547005,1.));
 float b=dot(ray,center);
 vec3 closest=ray*b-center;
 float h=1.-dot(closest,closest);
 if(h<0.||b<=0.)discard;
 float t=b-sqrt(h);
 if(t<=0.)discard;
 vec3 n=normalize(ray*t-center);
 vec3 p=axisRight*n.x+axisUp*n.y+axisForward*n.z;
 float lon=atan(p.z,p.x);
 vec2 tex=vec2(fract(.5-lon/6.283185307+spin),.5-asin(clamp(p.y,-1.,1.))/3.141592654);
 vec3 base=texture(texture0,tex).rgb;
 float light=max(0.,dot(p,sun));
 vec3 color=base*pow(.025+.975*light,1./2.2);
 if(emissive>.5)color=base*(.65+.35*sqrt(max(0.,-dot(ray,n))));
 finalColor=vec4(color,1.);
}
)GLSL";
constexpr const char* names[]={"sun","mercury","venus_atmosphere","earth_daymap","mars","jupiter","saturn","uranus","neptune"};
constexpr double periods[]={25.38,58.646,-243.025,.99726968,1.025957,.41354,.444,-.718,.671};
void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,name),a,SHADER_UNIFORM_VEC3);}
void scalar(Shader s,const char* name,double x){float v=float(x);SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_FLOAT);}
}
BodyGpu::~BodyGpu(){for(auto t:maps_)if(t.id)UnloadTexture(t);if(shader_.id)UnloadShader(shader_);}
bool BodyGpu::draw(int id,Vec position,double radius,const Camera& cam,int w,int h,double jd,bool world){
 if(id<0||id>=int(maps_.size())||shaderFailed_||radius<=0)return false;
 Vec delta=position-cam.position,f=cam.forward(),r=cam.right(),u=cam.up();
 Vec c{delta.dot(r),delta.dot(u),delta.dot(f)};
 if(c.length()<=radius)return false;
 auto bounds=bodyBounds(c,radius,w,h);if(!bounds)return false;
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
 scalar(shader_,"spin",std::remainder((jd-2451545.)/periods[id],1.));scalar(shader_,"emissive",id==0?1:0);
 BeginShaderMode(shader_);
 DrawTexturePro(t,{0,0,float(t.width),float(t.height)},{float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},{0,0},0,WHITE);
 EndShaderMode();return true;
}
}
