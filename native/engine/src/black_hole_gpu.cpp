#include "atlas/black_hole_gpu.hpp"
#include "rlgl.h"
#include <algorithm>
#include <stdexcept>
namespace ua {
namespace {
constexpr const char* fs=R"GLSL(#version 330 core
uniform vec2 viewport;
uniform float observer,inclination,brightness,clockTime,angularStep;
uniform int lensing,diskOn,shiftOn;
out vec4 finalColor;
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
vec3 sky(vec3 d){
 vec3 p=d*180.;vec3 f=fract(p)-.5;float h=hash(floor(p));
 float star=exp(-dot(f,f)*110.)*step(.986,h);
 float band=exp(-abs(dot(d,normalize(vec3(.3,1.,.6))))*8.);
 return vec3(.0007,.001,.003)+band*vec3(.014,.012,.02)+star*vec3(.8,.87,1.)*2.;
}
vec2 derivative(vec2 q){return vec2(q.y,3.*q.x*q.x-q.x);}
vec2 rk(vec2 q,float h){
 vec2 a=derivative(q),b=derivative(q+a*h*.5),c=derivative(q+b*h*.5),d=derivative(q+c*h);
 return q+h*(a+2.*b+2.*c+d)/6.;
}
vec3 diskColor(vec3 p,vec3 backward){
 float r=length(p),a=atan(p.z,p.x);
 float edge=smoothstep(6.,6.5,r)*(1.-smoothstep(17.,20.,r));
 float heat=pow(6./r,.75);
 float texture=.73+.18*sin(a*7.+r*2.7-clockTime*pow(10./r,1.5))+.09*sin(a*19.-r*5.+clockTime);
 vec3 c=mix(vec3(1.,.10,.014),vec3(1.,.88,.59),heat);
 vec3 velocity=normalize(vec3(-p.z,0.,p.x));
 float shift=1.;
 if(shiftOn==1)shift=sqrt(max(.01,1.-3./r))/max(.3,1.+dot(velocity,backward)/sqrt(r-2.));
 return c*edge*texture*pow(6./r,2.)*pow(shift,3.)*brightness*5.;
}
vec3 flatRay(vec3 o,vec3 d){
 float b=dot(o,d),h=b*b-dot(o,o)+4.;
 float stop=1e8;if(h>=0.){float t=-b-sqrt(h);if(t>0.)stop=t;}
 if(diskOn==1&&abs(d.y)>1e-7){
  float t=-o.y/d.y;vec3 p=o+t*d;float r=length(p);
  if(t>0.&&t<stop&&r>=6.&&r<=20.)return diskColor(p,d);
 }
 return stop<1e7?vec3(0.):sky(d);
}
vec3 curvedRay(vec3 er,vec3 d,vec3 right){
 float radial=-dot(er,d);vec3 lateral=d+er*radial;float sine=length(lateral);
 if(sine<1e-7)return vec3(0.);
 vec3 tangent=lateral/sine;
 float impact=observer*sine/sqrt(1.-2./observer);
 vec2 q=vec2(1./observer,radial/impact);
 float phi=0.;
 // Disk crossings are evaluated in the ray plane before the terminal event.
 float previousY=er.y/ q.x;
 for(int i=0;i<768;i++){
  float h=min(angularStep,.05*impact);
  vec2 next=rk(q,h);
  bool capture=next.x>=.5,escape=next.x<=0.&&next.y<0.;
  float frac=1.;
  if(capture)frac=clamp((.5-q.x)/(next.x-q.x),0.,1.);
  if(escape)frac=clamp(q.x/(q.x-next.x),0.,1.);
  float angle=phi+h*frac;
  vec3 radialDir=er*cos(angle)+tangent*sin(angle);
  // A y=0 crossing is located in angle, rather than interpolating divergent Cartesian positions.
  float nextY=radialDir.y;
  if(diskOn==1&&previousY*nextY<0.){
   float oldY=(er*cos(phi)+tangent*sin(phi)).y;
   float t=clamp(oldY/(oldY-nextY),0.,1.);
   float crossAngle=mix(phi,angle,t);
   vec2 crossQ=rk(q,h*frac*t);
   if(crossQ.x>0.){
    float r=1./crossQ.x;
    if(r>=6.&&r<=20.){
     vec3 rd=er*cos(crossAngle)+tangent*sin(crossAngle);
     vec3 td=-er*sin(crossAngle)+tangent*cos(crossAngle);
     float tangential=clamp(impact*crossQ.x*sqrt(max(0.,1.-2.*crossQ.x)),0.,1.);
     vec3 backward=rd*(-sign(crossQ.y)*sqrt(max(0.,1.-tangential*tangential)))+td*tangential;
     return diskColor(rd*r,backward);
    }
   }
  }
  if(capture)return vec3(0.);
  if(escape)return sky(normalize(radialDir));
  previousY=nextY;q=next;phi=angle;
 }
 return vec3(0.); // finite integration budget, unresolved rays
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 er=vec3(0.,cos(inclination),sin(inclination));
 vec3 right=vec3(1.,0.,0.),up=normalize(cross(right,-er));
 vec3 d=normalize(-er+1.1547005*(right*uv.x+up*uv.y));
 vec3 color=lensing==1?curvedRay(er,d,right):flatRay(er*observer,d);
 finalColor=vec4(pow(clamp(1.-exp(-color),0.,1.),vec3(1./2.2)),1.);
}
)GLSL";
void scalar(Shader s,const char* name,double x){float v=float(x);SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_FLOAT);}
void integer(Shader s,const char* name,bool x){int v=x?1:0;SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_INT);}
}
BlackHoleGpu::~BlackHoleGpu(){if(target_.id)UnloadRenderTexture(target_);if(shader_.id)UnloadShader(shader_);}
void BlackHoleGpu::resize(int w,int h){
 if(w==width_&&h==height_&&target_.id)return;
 if(target_.id)UnloadRenderTexture(target_);
 target_=LoadRenderTexture(w,h);if(!IsRenderTextureValid(target_))throw std::runtime_error("Black hole framebuffer allocation failed");
 SetTextureFilter(target_.texture,TEXTURE_FILTER_BILINEAR);width_=w;height_=h;
}
void BlackHoleGpu::draw(const BlackHoleView& v){
 if(!shader_.id){shader_=LoadShaderFromMemory(nullptr,fs);if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};throw std::runtime_error("Black hole GLSL compilation failed");}}
 const double scales[]={.35,.55,.85},steps[]={.045,.025,.014};
 int quality=std::clamp(v.quality,0,2);
 resize(std::max(1,int(GetRenderWidth()*scales[quality])),std::max(1,int(GetRenderHeight()*scales[quality])));
 float viewport[]={float(width_),float(height_)};
 SetShaderValue(shader_,GetShaderLocation(shader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 scalar(shader_,"observer",v.radius);scalar(shader_,"inclination",v.inclination);scalar(shader_,"brightness",v.brightness);
 scalar(shader_,"clockTime",v.time);scalar(shader_,"angularStep",steps[quality]);
 integer(shader_,"lensing",v.lensing);integer(shader_,"diskOn",v.disk);integer(shader_,"shiftOn",v.shift);
 BeginTextureMode(target_);ClearBackground(BLACK);BeginShaderMode(shader_);DrawRectangle(0,0,width_,height_,WHITE);EndShaderMode();EndTextureMode();
 DrawTexturePro(target_.texture,{0,0,float(width_),-float(height_)},{0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,WHITE);
}
}
