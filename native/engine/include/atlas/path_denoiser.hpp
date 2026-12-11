#pragma once
#include "atlas/denoise_policy.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>
#ifdef UA_WITH_OIDN
#include <OpenImageDenoise/oidn.h>
#endif
namespace ua {
// Optional CPU OIDN preview. Never overwrites the unbiased accumulation.
// The inexpensive GLSL display filter is available in every build.
class PathDenoiser {
 Texture2D filtered_{};
 int samples_=0;
 bool failed_=false;
#ifdef UA_WITH_OIDN
 OIDNDevice device_{};
#endif
 public:
 PathDenoiser()=default;
 PathDenoiser(const PathDenoiser&)=delete;
 PathDenoiser& operator=(const PathDenoiser&)=delete;
 ~PathDenoiser(){
  if(filtered_.id)UnloadTexture(filtered_);
#ifdef UA_WITH_OIDN
  if(device_)oidnReleaseDevice(device_);
#endif
 }
 void reset(){samples_=0;}
 Texture2D display(Texture2D raw,int samples,bool& external,Texture2D normal={},Texture2D albedo={}){
  external=false;
#ifdef UA_WITH_OIDN
  if(samples<samples_||raw.width!=filtered_.width||raw.height!=filtered_.height)samples_=0;
  if(!failed_&&samples!=samples_&&denoiseCheckpoint(samples,raw.width,raw.height)){
   if(!device_){
    device_=oidnNewDevice(OIDN_DEVICE_TYPE_CPU);
    if(device_)oidnCommitDevice(device_);
    if(!device_||oidnGetDeviceError(device_,nullptr)!=OIDN_ERROR_NONE)failed_=true;
   }
   if(!failed_){
    rlDrawRenderBatchActive();
    auto* data=static_cast<float*>(rlReadTexturePixels(raw.id,raw.width,raw.height,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32));
    if(data){
     std::size_t count=std::size_t(raw.width)*raw.height;
     std::vector<float> input(count*3),output(count*3);
     for(std::size_t i=0;i<count;++i){
      float a=std::clamp(data[4*i+3],0.f,1.f);
      for(int c=0;c<3;++c){float v=a>.001f?data[4*i+c]/a:0.f;input[3*i+c]=std::isfinite(v)?std::max(0.f,v):0.f;}
     }
     std::vector<float> normals,albedos;
     if(normal.id&&albedo.id&&normal.width==raw.width&&normal.height==raw.height&&albedo.width==raw.width&&albedo.height==raw.height){
      auto* n=static_cast<float*>(rlReadTexturePixels(normal.id,raw.width,raw.height,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32));
      auto* a=static_cast<float*>(rlReadTexturePixels(albedo.id,raw.width,raw.height,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32));
      if(n&&a){
       normals.resize(count*3);albedos.resize(count*3);
       for(std::size_t i=0;i<count;++i)for(int c=0;c<3;++c){
        normals[3*i+c]=n[4*i+3]>0.f&&std::isfinite(n[4*i+c])?std::clamp(n[4*i+c],-1.f,1.f):0.f;
        albedos[3*i+c]=a[4*i+3]>0.f&&std::isfinite(a[4*i+c])?std::clamp(a[4*i+c],0.f,1.f):0.f;
       }
      }
      if(n)MemFree(n);if(a)MemFree(a);
     }
     OIDNFilter filter=oidnNewFilter(device_,"RT");
     if(filter){
      oidnSetSharedFilterImage(filter,"color",input.data(),OIDN_FORMAT_FLOAT3,raw.width,raw.height,0,0,0);
      oidnSetSharedFilterImage(filter,"output",output.data(),OIDN_FORMAT_FLOAT3,raw.width,raw.height,0,0,0);
      if(!normals.empty()&&!albedos.empty()){
       oidnSetSharedFilterImage(filter,"normal",normals.data(),OIDN_FORMAT_FLOAT3,raw.width,raw.height,0,0,0);
       oidnSetSharedFilterImage(filter,"albedo",albedos.data(),OIDN_FORMAT_FLOAT3,raw.width,raw.height,0,0,0);
       oidnSetFilterBool(filter,"cleanAux",true);
      }
      oidnSetFilterBool(filter,"hdr",true);oidnCommitFilter(filter);oidnExecuteFilter(filter);
      const char* error=nullptr;
      if(oidnGetDeviceError(device_,&error)==OIDN_ERROR_NONE){
       for(std::size_t i=0;i<count;++i){
        float a=std::clamp(data[4*i+3],0.f,1.f);
        // Preserve exact coverage. Retain original radiance at silhouettes.
        for(int c=0;c<3;++c)if(a>.995f&&std::isfinite(output[3*i+c]))data[4*i+c]=std::max(0.f,output[3*i+c])*a;
       }
       if(filtered_.id&&(filtered_.width!=raw.width||filtered_.height!=raw.height)){UnloadTexture(filtered_);filtered_={};}
       if(!filtered_.id){
        Image im{data,raw.width,raw.height,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
        filtered_=LoadTextureFromImage(im);
        if(filtered_.id){SetTextureFilter(filtered_,TEXTURE_FILTER_BILINEAR);SetTextureWrap(filtered_,TEXTURE_WRAP_CLAMP);}
       }else UpdateTexture(filtered_,data);
       if(filtered_.id){samples_=samples;TraceLog(LOG_INFO,"OIDN path preview: %d spp",samples);}
      }else{failed_=true;TraceLog(LOG_WARNING,"OIDN preview failed: %s",error?error:"unknown");}
      oidnReleaseFilter(filter);
     }else failed_=true;
     MemFree(data);
    }else failed_=true;
   }
  }
  if(filtered_.id&&samples_>0&&samples>=samples_&&raw.width==filtered_.width&&raw.height==filtered_.height){external=true;return filtered_;}
#else
  (void)samples;
#endif
  return raw;
 }
};
}
