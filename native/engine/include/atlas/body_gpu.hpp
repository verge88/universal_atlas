#pragma once
#include "atlas/body_visual.hpp"
#include "raylib.h"
#include <array>
namespace ua {
class BodyGpu {
 Shader shader_{};
 std::array<Texture2D,9> maps_{};
 std::array<bool,9> attempted_{};
 bool shaderFailed_{};
 bool atmosphere_=true;
 public:
 ~BodyGpu();
 void atmosphere(bool on){atmosphere_=on;}
 bool draw(int id,Vec position,double radius,const Camera& cam,int w,int h,double jd,bool world);
};
}
