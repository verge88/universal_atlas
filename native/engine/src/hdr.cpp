#include "atlas/hdr.hpp"
#include "rlgl.h"
#include <algorithm>
#include <stdexcept>
namespace ua {
namespace {
constexpr const char* post=R"GLSL(#version 330 core
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 pixelSize;
uniform float exposure;
uniform int bloomOn;
uniform float bloomThreshold;
out vec4 finalColor;
vec3 highlight(vec2 uv){
 vec3 c=max(texture(texture0,uv).rgb,vec3(0.));
 float l=max(max(c.r,c.g),c.b);return c*max(0.,l-bloomThreshold)/max(l,.0001);
}
vec3 filmic(vec3 c){return clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);}
vec3 srgb(vec3 x){return mix(12.92*x,1.055*pow(x,vec3(1./2.4))-.055,step(vec3(.0031308),x));}
void main(){
 vec3 c=max(texture(texture0,fragTexCoord).rgb,vec3(0.));
 if(bloomOn==1){
  vec3 glow=highlight(fragTexCoord)*.20;
  for(int i=0;i<8;i++){float a=float(i)*.785398163;vec2 d=vec2(cos(a),sin(a))*pixelSize;
   glow+=highlight(fragTexCoord+d*5.)*.065+highlight(fragTexCoord+d*14.)*.035;}
  c+=glow*.22;
 }
 finalColor=vec4(srgb(filmic(c*exp2(exposure))),1.);
}
)GLSL";
}
PlanetHdr::~PlanetHdr(){if(target_.id)UnloadRenderTexture(target_);if(post_.id)UnloadShader(post_);}
bool PlanetHdr::begin(int w,int h){
 if(!supported_)return false;
 w=std::max(1,w);h=std::max(1,h);
 if(!post_.id){post_=LoadShaderFromMemory(nullptr,post);if(!post_.id||post_.id==rlGetShaderIdDefault()){post_={};supported_=false;TraceLog(LOG_WARNING,"HDR display shader failed; using direct rendering");return false;}}
 if(!target_.id||width_!=w||height_!=h){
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
void PlanetHdr::end(double ev,bool bloom,double threshold){
 EndTextureMode();float e=float(ev),pixel[]={1.f/width_,1.f/height_};int b=bloom?1:0;
 SetShaderValue(post_,GetShaderLocation(post_,"exposure"),&e,SHADER_UNIFORM_FLOAT);
 SetShaderValue(post_,GetShaderLocation(post_,"pixelSize"),pixel,SHADER_UNIFORM_VEC2);
 SetShaderValue(post_,GetShaderLocation(post_,"bloomOn"),&b,SHADER_UNIFORM_INT);
 float cutoff=float(std::max(.01,threshold));
 SetShaderValue(post_,GetShaderLocation(post_,"bloomThreshold"),&cutoff,SHADER_UNIFORM_FLOAT);
 BeginShaderMode(post_);
 DrawTexturePro(target_.texture,{0,0,float(width_),-float(height_)},{0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,WHITE);
 EndShaderMode();
}
}
