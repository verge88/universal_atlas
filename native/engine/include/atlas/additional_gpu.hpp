#pragma once
#include "atlas/core.hpp"
#include "atlas/orbital_visibility.hpp"
#include "raylib.h"
#include <map>
namespace ua {
class AdditionalGpu {
 Shader shader_{};
 std::map<std::string,Texture2D> maps_;
 std::map<std::string,Texture2D> exoMaps_;
 struct ShapeEntry {Texture2D texture{};double bound=1.;};
 std::map<unsigned,ShapeEntry> shapes_;
 bool failed_{};
 public:
 AdditionalGpu()=default;
 ~AdditionalGpu();
 AdditionalGpu(const AdditionalGpu&)=delete;
 AdditionalGpu& operator=(const AdditionalGpu&)=delete;
 bool draw(const Object& object,const Camera& cam,int w,int h,double exposure,bool adaptiveExposure,std::span<const OpaqueSphere> blockers={},double jd=2451545.,Vec lamp={},bool atmosphere=true,bool clouds=true,int cloudQuality=2);
};
}
