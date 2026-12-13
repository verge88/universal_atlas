#pragma once
#include "atlas/height_tiles.hpp"
#include "atlas/color_gpu.hpp"
#include "atlas/planet_shaders.hpp"
#include "raylib.h"
#include <future>
#include <unordered_map>
namespace ua {
class HeightGpu {
 struct Resident {HeightTile tile;int slot;std::uint64_t used;};
 Mesh grid_{};
 Texture2D atlas_{};
 ColorGpu colors_;
 std::unordered_map<std::uint64_t,Resident> cache_;
 std::vector<int> free_;
 std::vector<Tile> active_;
 std::future<std::vector<HeightTile>> pending_;
 std::uint64_t frame_{};
 bool failed_{};
 bool init();
 bool upload(HeightTile tile);
 public:
 HeightGpu()=default;
 ~HeightGpu();
 HeightGpu(const HeightGpu&)=delete;
 HeightGpu& operator=(const HeightGpu&)=delete;
 void reset();
 bool prepare(const SurfaceCamera& camera,std::size_t budget);
 void prepareColor(const std::filesystem::path& path,int mib,const SurfaceCamera& cam,const std::optional<ExoSurface>& model={},int quality=2){if(model)colors_.prepareModel(*model,quality,mib,cam.position/cam.radiusM,active_);else colors_.prepare(path,mib,cam,active_);}
 std::size_t colorCached()const{return colors_.cached();}
 std::size_t colorBytes()const{return colors_.bytes();}
 void render(const SurfaceCamera& camera,double scale,Material material,PlanetShaders& shaders);
 std::size_t active()const{return active_.size();}
 std::size_t cached()const{return cache_.size();}
};
}
