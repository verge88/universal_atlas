#include "atlas/terrain_worker.hpp"
#include <chrono>
#include <stdexcept>
namespace ua {
void TerrainWorker::start(std::vector<Tile> tiles,double r,unsigned seed,bool ocean,std::shared_ptr<const ElevationGrid> dem){
 if(busy())throw std::logic_error("Terrain worker busy");
 task_=std::async(std::launch::async,[tiles=std::move(tiles),r,seed,ocean,dem=std::move(dem)]{
  std::vector<PatchResult> out;out.reserve(tiles.size());
  for(const auto& t:tiles)out.push_back({t.id,buildPatch(t,r,seed,12,ocean,dem.get())});
  return out;
 });
}
std::optional<std::vector<PatchResult>> TerrainWorker::poll(){
 if(!busy()||task_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};
 return task_.get();
}
void TerrainWorker::drain(){if(busy())(void)task_.get();}
}
