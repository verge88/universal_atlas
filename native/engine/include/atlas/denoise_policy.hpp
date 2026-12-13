#pragma once
#include <cstdint>
namespace ua {
inline bool denoiseCheckpoint(int samples,int width,int height){
 return width>0&&height>0&&std::int64_t(width)*height<=1048576&&(samples==8||samples==32||samples==128||samples==256);
}
}
