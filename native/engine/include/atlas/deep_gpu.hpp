#pragma once
#include "atlas/deep_space.hpp"
#include "atlas/stellar_evolution.hpp"
#include "atlas/star_gpu.hpp"
#include "raylib.h"
namespace ua {
class DeepGpu {
 Shader volume_{},evolution_{};
 Texture2D nebulaVolume_{};
 bool evolutionFailed_=false;
 StarGpu stars_;
 std::vector<Object> points_;
 std::vector<std::size_t> ids_;
 DeepKind kind_=DeepKind::spiral;
 std::uint32_t seed_=42;
 std::size_t count_=0;
 public:
 ~DeepGpu();
 DeepGpu()=default;
 DeepGpu(const DeepGpu&)=delete;
 DeepGpu& operator=(const DeepGpu&)=delete;
 bool drawEvolution(double mass,double age,double time,int quality,double zoom,bool magneticMap);
 void draw(const Camera& cam,DeepKind kind,std::uint32_t seed,std::size_t count,int steps,bool dust,bool stars);
};
}
