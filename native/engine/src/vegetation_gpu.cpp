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
void VegetationGpu::upload(const ScatterGeometry& batch){
 releaseMesh();anchor_=batch.anchor;valid_=true;
 if(batch.positions.empty())return;
 auto copy=[](const auto& a){using T=typename std::decay_t<decltype(a)>::value_type;auto* p=static_cast<T*>(MemAlloc(a.size()*sizeof(T)));if(p)std::memcpy(p,a.data(),a.size()*sizeof(T));return p;};
 mesh_.vertexCount=int(batch.positions.size()/3);mesh_.triangleCount=mesh_.vertexCount/3;
 mesh_.vertices=copy(batch.positions);mesh_.normals=copy(batch.normals);mesh_.texcoords=copy(batch.texcoords);mesh_.colors=copy(batch.colors);
 if(!mesh_.vertices||!mesh_.normals||!mesh_.texcoords||!mesh_.colors){releaseMesh();return;}
 UploadMesh(&mesh_,false);count_=meshCount_=batch.count;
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
  requested_=cam.position;requestedValid_=true;pending_=std::async(std::launch::async,[model,p=requested_,quality]{return buildScatterGeometry(exoScatter(model,p,quality),quality);});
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
