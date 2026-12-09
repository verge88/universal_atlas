#include "atlas/planet_shaders.hpp"
#include "rlgl.h"
#include <string>
#include <stdexcept>
namespace ua {
namespace {
constexpr const char* common=R"GLSL(
uniform vec3 observer,sun,betaR;
uniform float betaM,scaleR,scaleM,outerRadius,cloudOn,cloudClock;
const float PI=3.14159265359;
vec2 hit(vec3 o,vec3 d,float r){
 float b=dot(o,d),h=b*b-dot(o,o)+r*r;
 if(h<0.)return vec2(1e8,-1e8);
 float q=sqrt(max(0.,h));return vec2(-b-q,-b+q);
}
vec2 densityAt(vec3 p){
 float h=max(0.,length(p)-1.);
 return exp(-h/vec2(scaleR,scaleM));
}
vec3 scatter(vec3 d,float limit,out vec3 trans){
 trans=vec3(1.);
 if(max(max(betaR.r,betaR.g),betaR.b)+betaM<=0.)return vec3(0.);
 vec2 h=hit(observer,d,outerRadius);
 float a=max(0.,h.x),b=min(limit,h.y);
 if(b<=a)return vec3(0.);
 float stepSize=(b-a)/10.;
 vec2 optical=vec2(0.);
 vec3 result=vec3(0.);
 float mu=clamp(dot(d,sun),-1.,1.),g=.76;
 float phaseR=3.*(1.+mu*mu)/(16.*PI);
 float phaseM=(1.-g*g)/(4.*PI*pow(max(.0001,1.+g*g-2.*g*mu),1.5));
 for(int i=0;i<10;i++){
  vec3 p=observer+d*(a+(float(i)+.5)*stepSize);
  vec2 local=densityAt(p)*stepSize;
  vec2 viewDepth=optical+local*.5;optical+=local;
  if(hit(p,sun,.994).x>0. && hit(p,sun,.994).y>0.)continue;
  float l=max(0.,hit(p,sun,outerRadius).y);
  vec2 lightDepth=vec2(0.);
  for(int j=0;j<4;j++)lightDepth+=densityAt(p+sun*l*(float(j)+.5)/4.)*l/4.;
  vec2 allDepth=viewDepth+lightDepth;
  vec3 attenuation=exp(-betaR*allDepth.x-vec3(betaM*allDepth.y));
  result+=attenuation*(betaR*local.x*phaseR+vec3(betaM*local.y*phaseM));
 }
 trans=exp(-betaR*optical.x-vec3(betaM*optical.y));
 return result*7.;
}
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float noise3(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);
}
vec4 clouds(vec3 d,float limit){
 if(cloudOn<.5)return vec4(0.);
 vec2 outer=hit(observer,d,1.010),inner=hit(observer,d,1.007);
 float a=max(0.,outer.x),b=min(limit,outer.y);
 if(inner.x>a)b=min(b,inner.x);
 else if(inner.y>a)a=max(a,inner.y);
 if(b<=a)return vec4(0.);
 float stepSize=(b-a)/5.,trans=1.;vec3 result=vec3(0.);
 for(int i=0;i<5;i++){
  vec3 p=observer+d*(a+(float(i)+.5)*stepSize);
  vec3 q=normalize(p)*8.+vec3(cloudClock,0.,0.);
  float n=.6*noise3(q)+.3*noise3(q*2.1)+.1*noise3(q*4.3);
  float h=(length(p)-1.007)/.003;
  float den=smoothstep(.48,.72,n)*max(0.,1.-abs(2.*h-1.));
  float alpha=1.-exp(-den*stepSize*1200.);
  float light=max(0.,dot(normalize(p),sun));
  vec3 col=mix(vec3(.055,.075,.12),vec3(.95,.91,.84),sqrt(light));
  result+=trans*alpha*col;trans*=1.-alpha;
 }
 return vec4(result,1.-trans);
}
vec3 finishColor(vec3 c){return pow(clamp(1.-exp(-max(c,vec3(0.))),0.,1.),vec3(1./2.2));}
)GLSL";
constexpr const char* skyBody=R"GLSL(
uniform vec3 viewForward,viewRight,viewUp;
uniform vec2 viewport;
out vec4 finalColor;
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 d=normalize(viewForward+1.1547005*(viewRight*uv.x+viewUp*uv.y));
 vec2 ground=hit(observer,d,.994);
 float limit=ground.x>0.?ground.x:1e6;
 vec3 tr;vec3 air=scatter(d,limit,tr);
 float disc=smoothstep(.99994,.99998,dot(d,sun));
 vec3 base=limit<1e5?vec3(0.):vec3(.001,.002,.006)+vec3(6.,5.2,3.8)*disc;
 vec4 cl=clouds(d,limit);
 finalColor=vec4(finishColor(base*tr*(1.-cl.a)+cl.rgb*tr+air),1.);
}
)GLSL";
constexpr const char* groundVS=R"GLSL(#version 330 core
in vec3 vertexPosition,vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform vec3 patchOrigin;
uniform float invRadius;
out vec3 worldPos,normal;
out vec4 albedo;
void main(){
 worldPos=patchOrigin+vertexPosition*invRadius;
 normal=vertexNormal;albedo=vertexColor;
 gl_Position=mvp*vec4(vertexPosition,1.);
}
)GLSL";
constexpr const char* groundBody=R"GLSL(
in vec3 worldPos,normal;
in vec4 albedo;
out vec4 finalColor;
void main(){
 vec3 delta=worldPos-observer;
 float distanceToSurface=max(1e-8,length(delta));
 vec3 d=delta/distanceToSurface,n=normalize(normal);
 float diffuse=max(0.,dot(n,sun));
 vec3 color=pow(albedo.rgb,vec3(2.2))*(.035+1.65*diffuse);
 if(albedo.a<.5){
  vec3 p=worldPos*1800.;
  vec3 wave=vec3(noise3(p+vec3(cloudClock,0,0)),noise3(p+vec3(0,3,0)),noise3(p+vec3(0,0,7)))-.5;
  n=normalize(n+wave*.035);
  float fresnel=.025+.975*pow(1.-max(0.,dot(n,-d)),5.);
  float spec=pow(max(0.,dot(reflect(-sun,n),-d)),90.)*max(0.,dot(n,sun));
  color=mix(vec3(.008,.045,.065)*(.1+diffuse),vec3(.12,.22,.35)*(.2+diffuse),fresnel)+vec3(2.8,2.4,1.8)*spec;
 }
 vec3 tr;vec3 air=scatter(d,distanceToSurface,tr);
 vec4 cl=clouds(d,distanceToSurface);
 finalColor=vec4(finishColor(color*tr*(1.-cl.a)+cl.rgb*tr+air),1.);
}
)GLSL";
void setVec(Shader s,const char* name,Vec p){const float a[]={float(p.x),float(p.y),float(p.z)};int l=GetShaderLocation(s,name);if(l>=0)SetShaderValue(s,l,a,SHADER_UNIFORM_VEC3);}
void setFloat(Shader s,const char* name,double x){float v=float(x);int l=GetShaderLocation(s,name);if(l>=0)SetShaderValue(s,l,&v,SHADER_UNIFORM_FLOAT);}
Shader compile(const char* vs,const char* body){
 std::string source=std::string("#version 330 core\n")+common+body;
 Shader s=LoadShaderFromMemory(vs,source.c_str());
 if(!s.id||s.id==rlGetShaderIdDefault())throw std::runtime_error("Planet shader compilation failed");
 return s;
}
}
PlanetShaders::~PlanetShaders(){if(sky_.id)UnloadShader(sky_);if(ground_.id)UnloadShader(ground_);}
void PlanetShaders::init(){if(!sky_.id)sky_=compile(nullptr,skyBody);if(!ground_.id)ground_=compile(groundVS,groundBody);}
void PlanetShaders::update(const SurfaceCamera& c,const PlanetEffects& e){
 init();auto p=atmospherePreset(e.profile);
 for(auto s:{sky_,ground_}){
  setVec(s,"observer",c.position/c.radiusM);setVec(s,"sun",sunDirection(e.sunAngle));setVec(s,"betaR",e.atmosphere?p.rayleigh:Vec{});
  setFloat(s,"betaM",e.atmosphere?p.mie:0);setFloat(s,"scaleR",p.scaleR);setFloat(s,"scaleM",p.scaleM);setFloat(s,"outerRadius",1+p.height);
  setFloat(s,"cloudOn",e.clouds&&p.clouds?1:0);setFloat(s,"cloudClock",e.clock);
 }
 Vec f=c.forward(),up=c.viewUp();setVec(sky_,"viewForward",f);setVec(sky_,"viewUp",up);setVec(sky_,"viewRight",f.cross(up).unit());
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};SetShaderValue(sky_,GetShaderLocation(sky_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
}
void PlanetShaders::sky(){BeginShaderMode(sky_);DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),WHITE);EndShaderMode();}
void PlanetShaders::patch(Vec origin,double radius){setVec(ground_,"patchOrigin",origin/radius);setFloat(ground_,"invRadius",1/radius);}
}
