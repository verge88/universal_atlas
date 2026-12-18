#pragma once
#include "atlas/vegetation.hpp"
#include "atlas/atmosphere.hpp"
#include "atlas/terrain.hpp"
#include "raylib.h"
#include <future>
namespace ua {
class VegetationGpu {
 Mesh mesh_{};Material material_{};Shader shader_{};
 std::future<ScatterGeometry> pending_;
 Vec anchor_{},requested_{};
 unsigned seed_{};double radius_{};ExoBiome biome_=ExoBiome::gas;
 int quality_=-1;bool valid_=false,requestedValid_=false,failed_=false;
 std::size_t count_=0,meshCount_=0;
 void releaseMesh();
 bool initialize();
 void upload(const ScatterGeometry& batch);
 public:
 VegetationGpu()=default;
 ~VegetationGpu();
 VegetationGpu(const VegetationGpu&)=delete;
 VegetationGpu& operator=(const VegetationGpu&)=delete;
 void reset();
 void draw(const SurfaceCamera& camera,double scale,const PlanetEffects& effects);
 std::size_t count()const{return count_;}
};
}
