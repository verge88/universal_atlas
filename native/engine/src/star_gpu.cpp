#include "atlas/star_gpu.hpp"
#include "atlas/precision.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <cstddef>
#include <algorithm>
#include <stdexcept>
namespace ua {
namespace {
constexpr int capacity=65536;
struct Instance{float hi[3],lo[3],color[3],radius,luminosity;};
constexpr const char* vs=R"GLSL(#version 330 core
layout(location=0) in vec2 corner;
layout(location=1) in vec3 positionHigh;
layout(location=2) in vec3 positionLow;
layout(location=3) in vec3 pointColor;
layout(location=4) in float pointRadius;
layout(location=5) in float luminosity;
uniform vec3 cameraHigh,cameraLow,forwardDir,rightDir,upDir;
uniform vec2 viewport;
uniform float focal;
out vec2 uv;
out vec3 rgb;
void main(){
 vec3 relative=(positionHigh-cameraHigh)+(positionLow-cameraLow);
 float z=dot(relative,forwardDir);
 uv=corner;rgb=pointColor;
 if(z<=1e-12){gl_Position=vec4(3.,3.,0.,1.);return;}
 vec2 center=vec2(dot(relative,rightDir),dot(relative,upDir))*focal/z;
 float radius=pointRadius;
 if(luminosity>0.){
  float distance=max(length(relative),1e-8);
  float mag=4.83-2.5*log(luminosity)/log(10.)+5.*log(distance/10.)/log(10.);
  // Display mapping preserves atlas visibility, not calibrated telescope photometry.
  radius=clamp(2.4-.25*mag,1.,7.);
  rgb*=clamp(.85-.085*mag,.17,1.);
 }
 vec2 pixel=center+corner*radius;
 gl_Position=vec4(pixel*2./viewport,0.,1.);
}
)GLSL";
constexpr const char* fs=R"GLSL(#version 330 core
in vec2 uv;
in vec3 rgb;
out vec4 outColor;
void main(){
 float r=dot(uv,uv);
 if(r>1.)discard;
 float alpha=exp(-r*3.5)*(1.-smoothstep(.72,1.,r));
 outColor=vec4(rgb,alpha);
}
)GLSL";
}
void StarGpu::init(){
 if(ready_)return;
 shader_=rlLoadShaderCode(vs,fs);
 if(!shader_||shader_==rlGetShaderIdDefault()){shader_=0;throw std::runtime_error("Native star GLSL compilation failed");}
 const char* names[]={"cameraHigh","cameraLow","forwardDir","rightDir","upDir","viewport","focal"};
 for(int i=0;i<7;++i){uniforms_[i]=rlGetLocationUniform(shader_,names[i]);if(uniforms_[i]<0)throw std::runtime_error("Missing native star shader uniform");}
 vao_=rlLoadVertexArray();if(!vao_||!rlEnableVertexArray(vao_))throw std::runtime_error("OpenGL vertex arrays unavailable");
 constexpr float corners[]={-1,-1,1,-1,1,1,-1,-1,1,1,-1,1};
 quad_=rlLoadVertexBuffer(corners,sizeof(corners),false);
 rlEnableVertexBuffer(quad_);rlSetVertexAttribute(0,2,RL_FLOAT,false,2*sizeof(float),0);rlEnableVertexAttribute(0);
 instances_=rlLoadVertexBuffer(nullptr,capacity*sizeof(Instance),true);
 if(!quad_||!instances_)throw std::runtime_error("Cannot allocate native star buffers");
 rlEnableVertexBuffer(instances_);
 auto attr=[](int index,int count,int offset){rlSetVertexAttribute(index,count,RL_FLOAT,false,sizeof(Instance),offset);rlEnableVertexAttribute(index);rlSetVertexAttributeDivisor(index,1);};
 attr(1,3,offsetof(Instance,hi));attr(2,3,offsetof(Instance,lo));attr(3,3,offsetof(Instance,color));attr(4,1,offsetof(Instance,radius));attr(5,1,offsetof(Instance,luminosity));
 rlDisableVertexArray();rlDisableVertexBuffer();ready_=true;
}
StarGpu::~StarGpu(){
 if(vao_)rlUnloadVertexArray(vao_);
 if(quad_)rlUnloadVertexBuffer(quad_);
 if(instances_)rlUnloadVertexBuffer(instances_);
 if(shader_)rlUnloadShaderProgram(shader_);
}
void StarGpu::draw(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model){
 init();if(ids.size()>capacity)throw std::runtime_error("Star GPU capacity exceeded");
 if(ids!=resident_){
  std::vector<Instance> data;data.reserve(ids.size());
  for(auto id:ids){const auto& o=objects.at(id);auto p=splitPosition(o.position);
   const bool star=o.kind==Kind::star,galaxy=o.kind==Kind::galaxy;
   const std::array<float,3> col=star?std::array<float,3>{.76f,.85f,1.f}:galaxy?std::array<float,3>{.96f,.59f,.88f}:std::array<float,3>{.22f,.88f,.72f};
   Instance a{};for(int k=0;k<3;++k){a.hi[k]=p.hi[k];a.lo[k]=p.lo[k];a.color[k]=col[k];}a.radius=star?2.f:galaxy?3.f:3.5f;
   if(star&&!model){a.luminosity=float(o.luminositySolar);if(o.colorIndex<90){float t=float(std::clamp((o.colorIndex+.3)/1.8,0.,1.));a.color[0]=.68f+.32f*t;a.color[1]=.78f+.15f*(1.f-t);a.color[2]=1.f-.54f*t;}}
   if(model){float warm=float(std::exp(-o.position.length()*4));a.color[0]=.12f+.25f*warm;a.color[1]=.20f+.08f*warm;a.color[2]=.34f-.14f*warm;a.radius=.95f;}data.push_back(a);
  }
  if(!data.empty())rlUpdateVertexBuffer(instances_,data.data(),int(data.size()*sizeof(Instance)),0);
  resident_=ids;++uploads_;
 }
 if(ids.empty()||w<=0||h<=0)return;
 const auto c=splitPosition(cam.position);
 auto f=cam.forward(),r=cam.right(),u=cam.up();
 const float forward[]={float(f.x),float(f.y),float(f.z)},right[]={float(r.x),float(r.y),float(r.z)},up[]={float(u.x),float(u.y),float(u.z)};
 const float viewport[]={float(w),float(h)},focal=float(h/(2*std::tan(pi/6)));
 rlDrawRenderBatchActive();rlEnableShader(shader_);
 rlSetUniform(uniforms_[0],c.hi.data(),RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[1],c.lo.data(),RL_SHADER_UNIFORM_VEC3,1);
 rlSetUniform(uniforms_[2],forward,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[3],right,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[4],up,RL_SHADER_UNIFORM_VEC3,1);
 rlSetUniform(uniforms_[5],viewport,RL_SHADER_UNIFORM_VEC2,1);rlSetUniform(uniforms_[6],&focal,RL_SHADER_UNIFORM_FLOAT,1);
 rlEnableVertexArray(vao_);rlDrawVertexArrayInstanced(0,6,int(ids.size()));rlDisableVertexArray();rlDisableShader();
}
}
