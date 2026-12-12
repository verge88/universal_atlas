#pragma once
#include "atlas/core.hpp"
#include "atlas/orbital_visibility.hpp"
#include "raylib.h"
namespace ua {
class AdditionalGpu {
 Shader shader_{};
 bool failed_{};
 public:
 AdditionalGpu()=default;
 ~AdditionalGpu();
 AdditionalGpu(const AdditionalGpu&)=delete;
 AdditionalGpu& operator=(const AdditionalGpu&)=delete;
 bool draw(const Object& object,const Camera& cam,int w,int h,double exposure,bool adaptiveExposure,std::span<const OpaqueSphere> blockers={},Vec lamp={});
};
}
