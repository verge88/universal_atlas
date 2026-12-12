#include "atlas/hdr.hpp"
#include "atlas/graphics_assets.hpp"
#include "rlgl.h"
#include <algorithm>
#include <stdexcept>
namespace ua {
namespace {
constexpr const char* post=R"GLSL(#version 330 core
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 pixelSize;
uniform float exposure,opacity;
uniform int bloomOn;
uniform float bloomThreshold;
uniform sampler2D bloomHalf,bloomQuarter,bloomEighth;
uniform sampler2D colorLut;
uniform int colorLutOn;
out vec4 finalColor;
vec3 highlight(vec2 uv){
 vec3 c=max(texture(texture0,uv).rgb,vec3(0.));
 float l=max(max(c.r,c.g),c.b);return c*max(0.,l-bloomThreshold)/max(l,.0001);
}
vec3 filmic(vec3 c){return clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);}
vec3 srgb(vec3 x){return mix(12.92*x,1.055*pow(x,vec3(1./2.4))-.055,step(vec3(.0031308),x));}
vec3 ocioDisplay(vec3 c){
 // 33^3 display LUT, log2(1+x) shaper spanning scene-linear 0..16.
 vec3 p=clamp(log2(1.+max(c,vec3(0.)))/log2(17.),0.,1.)*32.;
 float z=floor(p.b),z1=min(32.,z+1.);
 vec2 a=(vec2(z*33.+p.r,p.g)+.5)/vec2(1089.,33.);
 vec2 b=(vec2(z1*33.+p.r,p.g)+.5)/vec2(1089.,33.);
 return clamp(mix(texture(colorLut,a).rgb,texture(colorLut,b).rgb,fract(p.b)),0.,1.);
}
void main(){
 vec3 c=max(texture(texture0,fragTexCoord).rgb,vec3(0.));
 if(bloomOn==1){
  vec3 glow=highlight(fragTexCoord)*.20;
  for(int i=0;i<8;i++){float a=float(i)*.785398163;vec2 d=vec2(cos(a),sin(a))*pixelSize;
   glow+=highlight(fragTexCoord+d*5.)*.065+highlight(fragTexCoord+d*14.)*.035;}
  c+=glow*.22;
 }else if(bloomOn==2){
  // All levels hold linear HDR radiance, not already tone-mapped colors.
  vec3 glow=.48*texture(bloomHalf,fragTexCoord).rgb+.32*texture(bloomQuarter,fragTexCoord).rgb+.20*texture(bloomEighth,fragTexCoord).rgb;
  // Wide-angle veiling glare and faint wavelength-dependent optical spread.
  vec3 wide=texture(bloomEighth,fragTexCoord).rgb;
  vec2 shift=(fragTexCoord-.5)*pixelSize*2.;
  vec3 dispersed=vec3(texture(bloomEighth,fragTexCoord+shift).r,wide.g,texture(bloomEighth,fragTexCoord-shift).b);
  c+=glow*.30+dispersed*.045;
 }
 vec3 exposed=c*exp2(exposure);
 finalColor=vec4(colorLutOn==1?ocioDisplay(exposed):srgb(filmic(exposed)),opacity);
}
)GLSL";
constexpr const char* downsample=R"GLSL(#version 330 core
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 sourcePixel;
uniform float bloomThreshold;
uniform int extractHighlights;
out vec4 finalColor;
vec3 sampleLight(vec2 uv){
 vec3 c=max(texture(texture0,uv).rgb,vec3(0.));
 if(extractHighlights==0)return c;
 float l=max(c.r,max(c.g,c.b));
 // Smooth knee suppresses visible threshold transitions during adaptation.
 float knee=max(.001,bloomThreshold*.5);
 float soft=clamp(l-bloomThreshold+knee,0.,2.*knee);
 float excess=max(l-bloomThreshold,soft*soft/(4.*knee));
 return c*max(excess,0.)/max(l,.0001);
}
void main(){
 // Normalized 13-tap tent filter, shared by every downsample level.
 vec2 p=sourcePixel;
 vec3 c=sampleLight(fragTexCoord)*.20;
 c+=(sampleLight(fragTexCoord+vec2(p.x,0.))+sampleLight(fragTexCoord-vec2(p.x,0.))+
     sampleLight(fragTexCoord+vec2(0.,p.y))+sampleLight(fragTexCoord-vec2(0.,p.y)))*.10;
 c+=(sampleLight(fragTexCoord+p)+sampleLight(fragTexCoord-p)+
     sampleLight(fragTexCoord+vec2(p.x,-p.y))+sampleLight(fragTexCoord+vec2(-p.x,p.y)))*.075;
 c+=(sampleLight(fragTexCoord+vec2(2.*p.x,0.))+sampleLight(fragTexCoord-vec2(2.*p.x,0.))+
     sampleLight(fragTexCoord+vec2(0.,2.*p.y))+sampleLight(fragTexCoord-vec2(0.,2.*p.y)))*.025;
 finalColor=vec4(c,1.);
}
)GLSL";
RenderTexture2D makeBloomTarget(int w,int h){
 RenderTexture2D t{};t.id=rlLoadFramebuffer();
 if(!t.id)return {};
 rlEnableFramebuffer(t.id);
 t.texture={rlLoadTexture(nullptr,w,h,PIXELFORMAT_UNCOMPRESSED_R16G16B16A16,1),w,h,1,PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
 if(t.texture.id)rlFramebufferAttach(t.id,t.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
 bool complete=t.texture.id&&rlFramebufferComplete(t.id);
 rlDisableFramebuffer();
 if(!complete){if(t.texture.id)rlUnloadTexture(t.texture.id);rlUnloadFramebuffer(t.id);return {};}
 SetTextureFilter(t.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(t.texture,TEXTURE_WRAP_CLAMP);
 return t;
}
}
void PlanetHdr::releaseBloom() noexcept{
 for(auto& level:bloomLevels_){
  if(level.texture.id)rlUnloadTexture(level.texture.id);
  if(level.id)rlUnloadFramebuffer(level.id);
  level={};
 }
}
bool PlanetHdr::prepareBloom(){
 if(!pyramidSupported_)return false;
 if(!downsample_.id){
  downsample_=LoadShaderFromMemory(nullptr,downsample);
  if(!downsample_.id||downsample_.id==rlGetShaderIdDefault()){
   downsample_={};pyramidSupported_=false;
   TraceLog(LOG_WARNING,"HDR bloom pyramid shader unavailable; using single-pass bloom");return false;
  }
 }
 if(bloomLevels_[0].id)return true;
 int w=width_,h=height_;
 for(auto& level:bloomLevels_){
  w=std::max(1,(w+1)/2);h=std::max(1,(h+1)/2);
  level=makeBloomTarget(w,h);
  if(!level.id){releaseBloom();pyramidSupported_=false;TraceLog(LOG_WARNING,"HDR bloom pyramid allocation failed; using single-pass bloom");return false;}
 }
 return true;
}
PlanetHdr::~PlanetHdr(){releaseBloom();if(colorLut_.id)UnloadTexture(colorLut_);if(target_.id)UnloadRenderTexture(target_);if(post_.id)UnloadShader(post_);if(downsample_.id)UnloadShader(downsample_);}
bool PlanetHdr::begin(int w,int h){
 if(!supported_)return false;
 w=std::max(1,w);h=std::max(1,h);
 if(!post_.id){post_=LoadShaderFromMemory(nullptr,post);if(!post_.id||post_.id==rlGetShaderIdDefault()){post_={};supported_=false;TraceLog(LOG_WARNING,"HDR display shader failed; using direct rendering");return false;}colorLut_=loadFloatAsset("display-lut.uaf",1089,33);}
 if(!target_.id||width_!=w||height_!=h){
  releaseBloom();
  if(target_.id)UnloadRenderTexture(target_);
  target_={};target_.id=rlLoadFramebuffer();
  if(target_.id){
   rlEnableFramebuffer(target_.id);
   target_.texture={rlLoadTexture(nullptr,w,h,PIXELFORMAT_UNCOMPRESSED_R16G16B16A16,1),w,h,1,PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
   target_.depth={rlLoadTextureDepth(w,h,true),w,h,1,19};
   rlFramebufferAttach(target_.id,target_.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
   rlFramebufferAttach(target_.id,target_.depth.id,RL_ATTACHMENT_DEPTH,RL_ATTACHMENT_RENDERBUFFER,0);
   bool complete=target_.texture.id&&target_.depth.id&&rlFramebufferComplete(target_.id);
   rlDisableFramebuffer();
   if(!complete){if(target_.texture.id)rlUnloadTexture(target_.texture.id);rlUnloadFramebuffer(target_.id);target_={};}
  }
  if(!target_.id){supported_=false;TraceLog(LOG_WARNING,"Planet HDR unavailable; using direct display transform");return false;}
  SetTextureFilter(target_.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(target_.texture,TEXTURE_WRAP_CLAMP);
  width_=w;height_=h;TraceLog(LOG_INFO,"Planet HDR RGBA16F framebuffer: %dx%d",w,h);
 }
 BeginTextureMode(target_);ClearBackground(BLACK);return true;
}
void PlanetHdr::end(double ev,bool bloom,double threshold,double opacity){
 EndTextureMode();
 float e=float(ev),pixel[]={1.f/width_,1.f/height_};
 float cutoff=float(std::max(.01,threshold));
 int b=bloom?1:0;
 if(bloom&&prepareBloom()){
  Texture2D source=target_.texture;
  for(std::size_t i=0;i<bloomLevels_.size();++i){
   auto& level=bloomLevels_[i];
   float step[]={1.f/source.width,1.f/source.height};
   int extract=i==0?1:0;
   BeginTextureMode(level);ClearBackground(BLACK);
   BeginShaderMode(downsample_);
   SetShaderValue(downsample_,GetShaderLocation(downsample_,"sourcePixel"),step,SHADER_UNIFORM_VEC2);
   SetShaderValue(downsample_,GetShaderLocation(downsample_,"bloomThreshold"),&cutoff,SHADER_UNIFORM_FLOAT);
   SetShaderValue(downsample_,GetShaderLocation(downsample_,"extractHighlights"),&extract,SHADER_UNIFORM_INT);
   DrawTexturePro(source,{0,0,float(source.width),-float(source.height)},{0,0,float(level.texture.width),float(level.texture.height)},{0,0},0,WHITE);
   EndShaderMode();EndTextureMode();
   source=level.texture;
  }
  b=2;
 }
 float alpha=float(std::clamp(opacity,0.,1.));SetShaderValue(post_,GetShaderLocation(post_,"opacity"),&alpha,SHADER_UNIFORM_FLOAT);
 SetShaderValue(post_,GetShaderLocation(post_,"exposure"),&e,SHADER_UNIFORM_FLOAT);
 SetShaderValue(post_,GetShaderLocation(post_,"pixelSize"),pixel,SHADER_UNIFORM_VEC2);
 SetShaderValue(post_,GetShaderLocation(post_,"bloomOn"),&b,SHADER_UNIFORM_INT);
 SetShaderValue(post_,GetShaderLocation(post_,"bloomThreshold"),&cutoff,SHADER_UNIFORM_FLOAT);
 BeginShaderMode(post_);
 int lutOn=colorLut_.id?1:0;SetShaderValue(post_,GetShaderLocation(post_,"colorLutOn"),&lutOn,SHADER_UNIFORM_INT);
 if(lutOn)SetShaderValueTexture(post_,GetShaderLocation(post_,"colorLut"),colorLut_);
 if(b==2){
  SetShaderValueTexture(post_,GetShaderLocation(post_,"bloomHalf"),bloomLevels_[0].texture);
  SetShaderValueTexture(post_,GetShaderLocation(post_,"bloomQuarter"),bloomLevels_[1].texture);
  SetShaderValueTexture(post_,GetShaderLocation(post_,"bloomEighth"),bloomLevels_[2].texture);
 }
 DrawTexturePro(target_.texture,{0,0,float(width_),-float(height_)},{0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,WHITE);
 EndShaderMode();
}
}
