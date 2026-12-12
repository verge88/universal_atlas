#include "atlas/vegetation_gpu.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <type_traits>
namespace ua {
namespace {
constexpr const char* vs=R"GLSL(#version 330 core
in vec3 vertexPosition,vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
uniform vec3 anchorDelta,windDirection;
uniform float windStrength,snowCover;
uniform float windClock;
out vec3 n,base;
out float dist,range;
void main(){
 vec3 p=vertexPosition;
 float phase=dot(p,vec3(.11,.07,.13))+windClock*1.7;
 p+=vertexTexCoord.y*(vec3(sin(phase)*.16,0.,cos(phase*.83)*.11)+windDirection*windStrength*(.65+.35*sin(phase)));
 gl_Position=mvp*vec4(p,1.);
 n=vertexNormal;base=mix(vertexColor.rgb,vec3(.84,.89,.92),snowCover*.65);dist=length(p+anchorDelta);range=vertexTexCoord.x;
}
)GLSL";
constexpr const char* fs=R"GLSL(#version 330 core
in vec3 n,base;
in float dist,range;
uniform vec3 sun,airTint;
uniform float lightGain,exposure,linearOutput,fogDensity;
out vec4 finalColor;
void main(){
 float fade=1.-smoothstep(range*.76,range,dist);
 // Screen-door distance fade retains depth writes and avoids sorted foliage.
 float dither=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
 if(fade<=dither)discard;
 float light=max(0.,dot(normalize(n),normalize(sun)));
 vec3 c=pow(base,vec3(2.2))*(.12+.88*light)*lightGain;
 c=mix(c,airTint*lightGain*.25,1.-exp(-dist*fogDensity));
 if(linearOutput<.5){c*=exp2(exposure);c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);c=pow(c,vec3(1./2.2));}
 finalColor=vec4(c,1.);
}
)GLSL";
struct Builder {
 Vec anchor;
 std::vector<float> p,n,uv;
 std::vector<unsigned char> colors;
 void triangle(Vec a,Vec b,Vec c,Vec color,double range,double fa=0,double fb=0,double fc=0){
  Vec normal=(b-a).cross(c-a).unit();
  if(normal.length()==0)return;
  for(Vec v:{a,b,c}){v=v-anchor;for(double x:{v.x,v.y,v.z})p.push_back(float(x));for(double x:{normal.x,normal.y,normal.z})n.push_back(float(x));
   for(double x:{color.x,color.y,color.z})colors.push_back(static_cast<unsigned char>(std::lround(255*std::clamp(x,0.,1.))));colors.push_back(255);}
  for(double f:{fa,fb,fc}){uv.push_back(float(range));uv.push_back(float(f));}
 }
 void cone(Vec base,Vec up,Vec u,Vec v,double height,double width,Vec color,double range,int sides,double flex){
  Vec tip=base+up*height;
  for(int j=0;j<sides;++j){double a=2*pi*j/sides,b=2*pi*(j+1)/sides;
   Vec x=base+(u*std::cos(a)+v*std::sin(a))*width,y=base+(u*std::cos(b)+v*std::sin(b))*width;
   triangle(x,y,tip,color,range,flex*.25,flex*.25,flex);
  }
 }
 void instance(const SurfaceInstance& i){
  Vec up=i.position.unit(),east=(std::abs(up.y)<.9?Vec{0,1,0}:Vec{1,0,0}).cross(up).unit(),north=up.cross(east);
  Vec u=east*std::cos(i.angle)+north*std::sin(i.angle),v=up.cross(u);
  Vec b=i.position-up*.12;double h=i.height,w=i.width*.5,r=scatterRange(i.kind);
  if(i.kind==ScatterKind::tree){
   cone(b,up,u,v,h*.78,w*.14,{.28,.17,.09},r,5,0);
   cone(b+up*h*.26,up,u,v,h*.65,w,i.color,r,6,.22);
   cone(b+up*h*.49,up,u,v,h*.51,w*.72,i.color*1.12,r,6,.45);
  }else if(i.kind==ScatterKind::shrub){
   cone(b,up,u,v,h,w,i.color,r,5,.65);
   cone(b+u*w*.5,up,u,v,h*.73,w*.64,i.color*1.1,r,4,.65);
  }else if(i.kind==ScatterKind::grass){
   for(int j=0;j<3;++j){double a=2*pi*j/3;Vec axis=u*std::cos(a)+v*std::sin(a);
    triangle(b-axis*w,b+axis*w,b+up*h+axis*w*.65,i.color,r,0,0,1.);}
  }else{
   Vec peak=b+up*h+u*w*.18;
   for(int j=0;j<6;++j){double a=2*pi*j/6,z=2*pi*(j+1)/6;
    Vec x=b+(u*std::cos(a)+v*std::sin(a))*w,y=b+(u*std::cos(z)+v*std::sin(z))*w;
    triangle(x,y,peak,i.color*(.87+.04*j),r);}
  }
 }
};
}
void VegetationGpu::releaseMesh(){if(mesh_.vertices)UnloadMesh(mesh_);mesh_={};count_=meshCount_=0;}
VegetationGpu::~VegetationGpu(){reset();if(material_.maps){material_.shader={rlGetShaderIdDefault(),rlGetShaderLocsDefault()};UnloadMaterial(material_);}if(shader_.id)UnloadShader(shader_);}
void VegetationGpu::reset(){
 if(pending_.valid()){try{(void)pending_.get();}catch(...){}}
 releaseMesh();valid_=requestedValid_=false;quality_=-1;
}
bool VegetationGpu::initialize(){
 if(failed_)return false;if(shader_.id)return true;
 shader_=LoadShaderFromMemory(vs,fs);
 if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};failed_=true;TraceLog(LOG_WARNING,"Surface scatter shader unavailable");return false;}
 material_=LoadMaterialDefault();material_.shader=shader_;return true;
}
void VegetationGpu::upload(const ScatterBatch& batch){
 releaseMesh();anchor_=batch.anchor;valid_=true;
 Builder b;b.anchor=anchor_;for(const auto& i:batch.instances)b.instance(i);
 if(b.p.empty())return;
 auto copy=[](const auto& a){using T=typename std::decay_t<decltype(a)>::value_type;auto* p=static_cast<T*>(MemAlloc(a.size()*sizeof(T)));if(p)std::memcpy(p,a.data(),a.size()*sizeof(T));return p;};
 mesh_.vertexCount=int(b.p.size()/3);mesh_.triangleCount=mesh_.vertexCount/3;
 mesh_.vertices=copy(b.p);mesh_.normals=copy(b.n);mesh_.texcoords=copy(b.uv);mesh_.colors=copy(b.colors);
 if(!mesh_.vertices||!mesh_.normals||!mesh_.texcoords||!mesh_.colors){releaseMesh();return;}
 UploadMesh(&mesh_,false);count_=meshCount_=batch.instances.size();
}
void VegetationGpu::draw(const SurfaceCamera& cam,double scale,const PlanetEffects& e){
 if(!e.exoplanet||!e.surfaceScatter||!e.exoplanet->solid()||cam.altitude()>700.){count_=0;return;}
 const auto model=*e.exoplanet;int quality=std::clamp(e.scatterQuality,0,2);
 if(seed_!=model.seed||radius_!=model.radiusM||biome_!=model.biome||quality_!=quality){reset();seed_=model.seed;radius_=model.radiusM;biome_=model.biome;quality_=quality;}
 if(!initialize())return;
 if(pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
  try{auto result=pending_.get();if((result.anchor-cam.position).length()<250.)upload(result);}
  catch(const std::exception& ex){TraceLog(LOG_WARNING,"Surface scatter worker: %s",ex.what());requestedValid_=false;}
 }
 double refresh=cam.altitude()<35.?12.:cam.altitude()<180.?35.:90.;
 if(!pending_.valid()&&(!requestedValid_||(requested_-cam.position).length()>refresh)){
  requested_=cam.position;requestedValid_=true;pending_=std::async(std::launch::async,[model,p=requested_,quality]{return exoScatter(model,p,quality);});
 }
 if(!valid_||!mesh_.vaoId||(anchor_-cam.position).length()>250.){count_=0;return;}
 count_=meshCount_;
 Vec delta=anchor_-cam.position,sun=e.actualSun.length()>0?e.actualSun.unit():sunDirection(e.sunAngle);
 auto vec=[&](const char* name,Vec v){float a[]={float(v.x),float(v.y),float(v.z)};SetShaderValue(shader_,GetShaderLocation(shader_,name),a,SHADER_UNIFORM_VEC3);};
 auto scalar=[&](const char* name,double v){float f=float(v);SetShaderValue(shader_,GetShaderLocation(shader_,name),&f,SHADER_UNIFORM_FLOAT);};
 vec("anchorDelta",delta);vec("sun",sun);vec("windDirection",e.localWeather.wind.unit());scalar("windStrength",std::min(.6,e.localWeather.wind.length()*.018));scalar("snowCover",e.localWeather.snowCover);vec("airTint",{.23,.38,.55});
 scalar("windClock",std::fmod(GetTime(),4096.));scalar("lightGain",std::clamp(e.lighting.solar*e.lighting.gain,0.,16.));scalar("exposure",e.exposure);scalar("linearOutput",e.hdr?1.:0.);scalar("fogDensity",e.atmosphere?.00010+.0014*e.localWeather.fog:0.);
 Matrix transform=MatrixIdentity();transform.m0=transform.m5=transform.m10=float(scale);transform.m12=float(delta.x*scale);transform.m13=float(delta.y*scale);transform.m14=float(delta.z*scale);
 rlDisableBackfaceCulling();DrawMesh(mesh_,material_,transform);rlEnableBackfaceCulling();
}
}
