#pragma once
#include "atlas/terrain.hpp"
#include "atlas/terrain_worker.hpp"
#include "atlas/planet_shaders.hpp"
#include "atlas/terrain_path_gpu.hpp"
#include "atlas/height_gpu.hpp"
#include "atlas/vegetation_gpu.hpp"
#include "raylib.h"
#include <unordered_map>
namespace ua {
class TerrainGpu {
 struct Patch {Mesh mesh{};Vec origin;std::uint64_t used{};};
 std::unordered_map<std::uint64_t,Patch> cache_;
 Material material_{};
 PlanetShaders shaders_;
 TerrainPathGpu path_;
 HeightGpu height_;
 ColorGpu cpuColors_;
 VegetationGpu vegetation_;
 bool gpuActive_=false;
 std::uint64_t revision_=1;
 bool pathActive_=false;
 bool ocean_{};
 std::shared_ptr<const ElevationGrid> dem_;
 bool ready_{};
 unsigned seed_{};
 double radius_{};
 std::uint64_t frame_{};
 std::size_t active_{};
 TerrainWorker worker_;
 std::vector<Tile> activeTiles_;
 void upload(std::uint64_t id,const SurfaceMesh& data);
 public:
 TerrainGpu()=default;
 ~TerrainGpu();
 TerrainGpu(const TerrainGpu&)=delete;
 TerrainGpu& operator=(const TerrainGpu&)=delete;
 void reset();
 void draw(const SurfaceCamera& camera,std::size_t budget,const PlanetEffects& effects);
 int mappedSurfaceWidth()const{return shaders_.surfaceMap().width;}
 std::size_t colorCached()const{return gpuActive_?height_.colorCached():cpuColors_.cached();}
 std::size_t colorBytes()const{return gpuActive_?height_.colorBytes():cpuColors_.bytes();}
 bool gpuActive()const{return gpuActive_;}
 bool pathActive()const{return pathActive_;}
 int pathSamples()const{return path_.samples();}
 std::size_t scatterCount()const{return vegetation_.count();}
 std::size_t active()const{return active_;}
 std::size_t cached()const{return gpuActive_?height_.cached():cache_.size();}
};
}
