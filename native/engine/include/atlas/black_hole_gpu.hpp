#pragma once
#include "atlas/relativity.hpp"
#include "raylib.h"
namespace ua {
class BlackHoleGpu {
 Shader shader_{};
 RenderTexture2D target_{};
 int width_{},height_{};
 void resize(int w,int h);
 public:
 BlackHoleGpu()=default;
 ~BlackHoleGpu();
 BlackHoleGpu(const BlackHoleGpu&)=delete;
 BlackHoleGpu& operator=(const BlackHoleGpu&)=delete;
 void draw(const BlackHoleView& view);
 int width()const{return width_;}
 int height()const{return height_;}
};
}
