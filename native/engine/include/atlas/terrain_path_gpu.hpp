#pragma once
#include "atlas/terrain_bvh.hpp"
#include "atlas/terrain.hpp"
#include "atlas/atmosphere.hpp"
#include "raylib.h"
#include "atlas/path_denoiser.hpp"
#include "atlas/path_guides.hpp"
#include "atlas/color_gpu.hpp"
#include <array>
namespace ua {
class TerrainPathGpu {
 Shader trace_{},display_{};
 PathDenoiser denoiser_;
 PathGuides guides_;
 Texture2D triangles_{},nodes_{};
 std::array<RenderTexture2D,2> targets_{};
 Vec anchor_{},previousPosition_{},previousSun_{},waveWind_{};
 std::uint64_t revision_{};
 int width_{},height_{},samples_{},front_{},previousBounces_{};
 double previousYaw_{},previousPitch_{},waveClock_{};
 Lighting previousLighting_{};
 unsigned previousMap_{};
 std::uint64_t previousColorRevision_{};
 double previousRoll_{};
 bool previousAir_{},previousReflected_{},previousInspection_{},failed_{},valid_{},state_{};
 bool init();
 bool resize(int w,int h);
 void releaseTargets();
 public:
 TerrainPathGpu()=default;
 ~TerrainPathGpu();
 TerrainPathGpu(const TerrainPathGpu&)=delete;
 TerrainPathGpu& operator=(const TerrainPathGpu&)=delete;
 bool needsGeometry(const SurfaceCamera& camera,std::uint64_t revision)const;
 bool geometry(std::vector<TraceTriangle> triangles,Vec anchor,std::uint64_t revision);
 void invalidate(){state_=false;samples_=0;}
 bool draw(const SurfaceCamera& camera,const PlanetEffects& effects,Texture2D map,ColorGpu* colors=nullptr);
 int samples()const{return samples_;}
};
}
