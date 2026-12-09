#pragma once
#include "atlas/terrain.hpp"
#include <future>
namespace ua {
struct PatchResult {std::uint64_t id;SurfaceMesh mesh;};
class TerrainWorker {
 std::future<std::vector<PatchResult>> task_;
 public:
 bool busy()const{return task_.valid();}
 void start(std::vector<Tile> tiles,double radius,unsigned seed,bool ocean,std::shared_ptr<const ElevationGrid> dem={});
 std::optional<std::vector<PatchResult>> poll();
 void drain();
};
}
