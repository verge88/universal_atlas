#pragma once
#include "atlas/core.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <array>
#include <cstdint>
namespace ua {
// Auxiliary buffers are optional and bounded to 80 MiB total at 1 Mpixel.
// They never alter the path integrator's progressive accumulator.
class PathGuides {
 std::array<RenderTexture2D,2> normals_{},history_{};
 RenderTexture2D albedo_{};
 Shader temporal_{};
 int w_{},h_{},current_{},front_{},historyNormal_{},lastSamples_{};
 bool ready_{},valid_{},failed_{};
 Vec oldF_{},oldR_{},oldU_{};
 static constexpr const char* temporalFS=R"GLSL(#version 330 core
uniform sampler2D texture0,historyColor,currentNormal,historyNormal;
uniform vec3 viewF,viewR,viewU,oldF,oldR,oldU;
uniform int reuseHistory,samples;
out vec4 finalColor;
void main(){
 ivec2 pixel=ivec2(gl_FragCoord.xy),size=textureSize(texture0,0);
 vec4 value=texelFetch(texture0,pixel,0);finalColor=value;
 if(reuseHistory==0||samples>=16||value.a<.995)return;
 vec4 n=texelFetch(currentNormal,pixel,0);if(n.w<=0.)return;
 vec2 p=(gl_FragCoord.xy-.5*vec2(size))/float(size.y);
 vec3 ray=normalize(viewF+1.154700538*(viewR*p.x+viewU*p.y));
 float z=dot(ray,oldF);if(z<=0.)return;
 vec2 uv=.5+vec2(dot(ray,oldR)*float(size.y)/float(size.x),dot(ray,oldU))/(z*1.154700538);
 if(any(lessThan(uv,vec2(.001)))||any(greaterThan(uv,vec2(.999))))return;
 ivec2 oldPixel=clamp(ivec2(uv*vec2(size)),ivec2(0),size-1);
 vec4 prevN=texelFetch(historyNormal,oldPixel,0);
 if(prevN.w<=0.||abs(prevN.w-n.w)>.035||dot(n.xyz,prevN.xyz)<.96)return;
 vec4 old=textureLod(historyColor,uv,0.);if(old.a<.995)return;
 vec3 lo=value.rgb,hi=value.rgb;
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
  ivec2 k=clamp(pixel+ivec2(x,y),ivec2(0),size-1);
  vec4 q=texelFetch(texture0,k,0),qn=texelFetch(currentNormal,k,0);
  if(q.a<.995||qn.w<=0.||dot(n.xyz,qn.xyz)<.90)continue;
  lo=min(lo,q.rgb);hi=max(hi,q.rgb);
 }
 vec3 history=clamp(old.rgb,lo,hi);
 float amount=.78*(1.-smoothstep(1.,16.,float(samples)));
 finalColor=vec4(mix(value.rgb,history,amount),value.a);
}
)GLSL";
 static RenderTexture2D target(int w,int h){
  RenderTexture2D t{};t.id=rlLoadFramebuffer();
  if(t.id){
   t.texture={rlLoadTexture(nullptr,w,h,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32,1),w,h,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
   if(t.texture.id)rlFramebufferAttach(t.id,t.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
  }
  if(!t.id||!t.texture.id||!rlFramebufferComplete(t.id)){release(t);return {};}
  SetTextureFilter(t.texture,TEXTURE_FILTER_POINT);SetTextureWrap(t.texture,TEXTURE_WRAP_CLAMP);return t;
 }
 static void release(RenderTexture2D& t){if(t.texture.id)rlUnloadTexture(t.texture.id);if(t.id)rlUnloadFramebuffer(t.id);t={};}
 static void integer(Shader s,const char* key,int value){int loc=GetShaderLocation(s,key);if(loc>=0)SetShaderValue(s,loc,&value,SHADER_UNIFORM_INT);}
 static void vector(Shader s,const char* key,Vec v){float p[]={float(v.x),float(v.y),float(v.z)};int loc=GetShaderLocation(s,key);if(loc>=0)SetShaderValue(s,loc,p,SHADER_UNIFORM_VEC3);}
 public:
 PathGuides()=default;
 PathGuides(const PathGuides&)=delete;
 PathGuides& operator=(const PathGuides&)=delete;
 ~PathGuides(){reset();if(temporal_.id)UnloadShader(temporal_);}
 void reset(){for(auto& t:normals_)release(t);for(auto& t:history_)release(t);release(albedo_);w_=h_=0;ready_=valid_=false;lastSamples_=0;}
 bool resize(int w,int h){
  if(w_==w&&h_==h)return ready_;
  reset();w_=w;h_=h;
  if(failed_||w<=0||h<=0||std::int64_t(w)*h>1048576)return false;
  if(!temporal_.id){temporal_=LoadShaderFromMemory(nullptr,temporalFS);if(!temporal_.id||temporal_.id==rlGetShaderIdDefault()){temporal_={};failed_=true;return false;}}
  for(auto& t:normals_)t=target(w,h);
  for(auto& t:history_){t=target(w,h);if(t.texture.id)SetTextureFilter(t.texture,TEXTURE_FILTER_BILINEAR);}
  albedo_=target(w,h);
  ready_=albedo_.id&&normals_[0].id&&normals_[1].id&&history_[0].id&&history_[1].id;
  if(!ready_){reset();w_=w;h_=h;TraceLog(LOG_WARNING,"Path guides unavailable; plain accumulation fallback");}
  return ready_;
 }
 bool ready()const{return ready_;}
 void nextGuides(){current_=1-current_;}
 RenderTexture2D normalTarget()const{return normals_[current_];}
 RenderTexture2D albedoTarget()const{return albedo_;}
 Texture2D normal()const{return ready_?normals_[current_].texture:Texture2D{};}
 Texture2D albedo()const{return ready_?albedo_.texture:Texture2D{};}
 void invalidateHistory(){valid_=false;}
 Texture2D temporal(Texture2D raw,Vec f,Vec r,Vec u,bool allowed,int samples){
  if(!ready_)return raw;
  if(!allowed)valid_=false;
  // Refresh late history only at convergence checkpoints, not every frame.
  if(valid_&&samples>=16&&samples!=16&&samples!=32&&samples!=128&&samples!=256)return raw;
  if(valid_&&samples==lastSamples_&&f.dot(oldF_)>.999999999&&u.dot(oldU_)>.999999999)return samples<16?history_[front_].texture:raw;
  int next=1-front_;
  BeginTextureMode(history_[next]);BeginShaderMode(temporal_);
  rlDrawRenderBatchActive();rlDisableColorBlend();
  integer(temporal_,"reuseHistory",valid_?1:0);integer(temporal_,"samples",samples);
  vector(temporal_,"viewF",f);vector(temporal_,"viewR",r);vector(temporal_,"viewU",u);
  vector(temporal_,"oldF",oldF_);vector(temporal_,"oldR",oldR_);vector(temporal_,"oldU",oldU_);
  SetShaderValueTexture(temporal_,GetShaderLocation(temporal_,"historyColor"),history_[front_].texture);
  SetShaderValueTexture(temporal_,GetShaderLocation(temporal_,"currentNormal"),normal());
  SetShaderValueTexture(temporal_,GetShaderLocation(temporal_,"historyNormal"),normals_[historyNormal_].texture);
  DrawTexturePro(raw,{0,0,float(w_),-float(h_)},{0,0,float(w_),float(h_)},{0,0},0,WHITE);
  rlDrawRenderBatchActive();rlEnableColorBlend();EndShaderMode();EndTextureMode();
  front_=next;historyNormal_=current_;oldF_=f;oldR_=r;oldU_=u;valid_=true;lastSamples_=samples;
  return samples<16?history_[front_].texture:raw;
 }
};
}
