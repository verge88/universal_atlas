#pragma once
#include "atlas/lighting.hpp"
#include "raylib.h"
#include <array>
namespace ua {
class PathGpu {
 Shader trace_{},display_{};
 Texture2D atlas_{};
 std::array<RenderTexture2D,2> targets_{};
 int width_{},height_{},samples_{},front_{};
 bool failed_{},hasState_{};
 Camera previous_{};
 double jd_{};
 int bounces_{};
 bool reflected_{};
 bool init();
 bool resize(int w,int h);
 void releaseTargets();
 public:
 PathGpu()=default;
 ~PathGpu();
 PathGpu(const PathGpu&)=delete;
 PathGpu& operator=(const PathGpu&)=delete;
 void invalidate(){hasState_=false;samples_=0;}
 int samples()const{return samples_;}
 int width()const{return width_;}
 int height()const{return height_;}
 bool draw(const Camera& camera,double jd,int bounces,double scale,bool reflected,bool adapt,double exposure,int selected,const std::vector<StellarEmitter>& stars);
};
}
