#pragma once
#include "raylib.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <cmath>
namespace ua {
// Portable little-endian UA graphics asset: UAF1 + uint32 width,height
// followed by row-major RGBA float32. Never interpret unvalidated dimensions.
inline Texture2D loadFloatAsset(const char* name,int expectedWidth=0,int expectedHeight=0){
 auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"graphics"/name;
 std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return {};
 auto size=in.tellg();in.seekg(0);
 char magic[4]{};std::uint32_t w=0,h=0;
 in.read(magic,4);in.read(reinterpret_cast<char*>(&w),4);in.read(reinterpret_cast<char*>(&h),4);
 if(!in||std::memcmp(magic,"UAF1",4)||!w||!h||w>8192||h>8192||
    (expectedWidth&&w!=std::uint32_t(expectedWidth))||(expectedHeight&&h!=std::uint32_t(expectedHeight)))return {};
 std::uint64_t count=std::uint64_t(w)*h*4;
 if(count>32ull*1024*1024||size!=std::streamoff(12+count*4))return {};
 std::vector<float> pixels(static_cast<std::size_t>(count));
 in.read(reinterpret_cast<char*>(pixels.data()),std::streamsize(count*4));
 if(!in)return {};
 for(float v:pixels)if(!std::isfinite(v))return {};
 Image image{pixels.data(),int(w),int(h),1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
 auto texture=LoadTextureFromImage(image);
 if(texture.id){SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(texture,TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Graphics asset loaded: %s (%u x %u)",name,w,h);}
 return texture;
}
}
