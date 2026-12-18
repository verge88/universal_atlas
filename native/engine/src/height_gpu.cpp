#include "atlas/height_gpu.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <unordered_set>
namespace ua {
HeightGpu::~HeightGpu(){reset();if(grid_.vertices)UnloadMesh(grid_);if(atlas_.id)UnloadTexture(atlas_);}
void HeightGpu::reset(){
 colors_.reset();
 if(pending_.valid()){try{(void)pending_.get();}catch(const std::exception& e){TraceLog(LOG_WARNING,"Height tile worker reset: %s",e.what());}}
 cache_.clear();active_.clear();free_.clear();for(int i=heightAtlasSlots-1;i>=0;--i)free_.push_back(i);
}
bool HeightGpu::init(){
 if(failed_)return false;if(atlas_.id&&grid_.vaoId)return true;
 constexpr int size=heightSide*heightAtlasColumns;
 atlas_={rlLoadTexture(nullptr,size,size,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32,1),size,size,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
 if(!atlas_.id){failed_=true;TraceLog(LOG_WARNING,"Height atlas unavailable; CPU terrain retained");return false;}
 SetTextureFilter(atlas_,TEXTURE_FILTER_POINT);SetTextureWrap(atlas_,TEXTURE_WRAP_CLAMP);
 auto data=sharedTerrainGrid();grid_.vertexCount=int(data.vertices.size()/3);grid_.triangleCount=int(data.indices.size()/3);
 grid_.vertices=static_cast<float*>(MemAlloc(data.vertices.size()*sizeof(float)));
 grid_.indices=static_cast<unsigned short*>(MemAlloc(data.indices.size()*sizeof(unsigned short)));
 if(!grid_.vertices||!grid_.indices){failed_=true;return false;}
 std::memcpy(grid_.vertices,data.vertices.data(),data.vertices.size()*sizeof(float));
 std::memcpy(grid_.indices,data.indices.data(),data.indices.size()*sizeof(unsigned short));
 UploadMesh(&grid_,false);
 if(!grid_.vaoId){failed_=true;TraceLog(LOG_WARNING,"Shared height grid unavailable; CPU terrain retained");return false;}
 reset();TraceLog(LOG_INFO,"GPU terrain grid: %d vertices, %d triangles; height atlas %dx%d / %d slots",grid_.vertexCount,grid_.triangleCount,size,size,heightAtlasSlots);return true;
}
bool HeightGpu::upload(HeightTile tile){
 if(cache_.contains(tile.tile.id))return true;if(free_.empty())return false;
 int slot=free_.back();free_.pop_back();int x=(slot%heightAtlasColumns)*heightSide,y=(slot/heightAtlasColumns)*heightSide;
 std::vector<float> packed(tile.heights.size()*4,0.f);for(std::size_t i=0;i<tile.heights.size();++i){packed[4*i]=tile.heights[i];packed[4*i+1]=tile.waterDepths[i];}
 UpdateTextureRec(atlas_,{float(x),float(y),float(heightSide),float(heightSide)},packed.data());
 auto id=tile.tile.id;std::vector<float>().swap(tile.heights);std::vector<float>().swap(tile.waterDepths);
 cache_.emplace(id,Resident{std::move(tile),slot,frame_});return true;
}
bool HeightGpu::prepare(const SurfaceCamera& cam,std::size_t budget){
 if(!init())return false;
 try{
  ++frame_;
  auto wanted=terrainTiles(cam.position/cam.radiusM,budget,.10,20,cam.seed,cam.ocean,cam.dem.get(),cam.radiusM);
  auto hierarchy=tileHierarchy(wanted);
  std::unordered_set<std::uint64_t> needed;for(auto t:hierarchy)needed.insert(t.id);
  // All six roots must be available before drawing; subsequent jobs are asynchronous.
  if(cache_.empty())for(int f=0;f<6;++f)if(!upload(buildHeightTile({f,0,-1,-1,2,std::uint64_t(f+1)},cam.radiusM,cam.seed,cam.ocean,cam.dem.get())))return false;
  auto makeRoom=[&]{
   if(!free_.empty())return true;auto oldest=cache_.end();
   for(auto it=cache_.begin();it!=cache_.end();++it)if(!needed.contains(it->first)&&(oldest==cache_.end()||it->second.used<oldest->second.used))oldest=it;
   if(oldest==cache_.end())return false;
   free_.push_back(oldest->second.slot);cache_.erase(oldest);return true;
  };
  if(pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
   for(auto& t:pending_.get())if(needed.contains(t.tile.id)&&!cache_.contains(t.tile.id)&&makeRoom())upload(std::move(t));
  }
  for(auto t:hierarchy)if(cache_.contains(t.id))cache_.at(t.id).used=frame_;
  active_=readyTerrainFrontier(wanted,[&](auto id){return cache_.contains(id);});
  if(!pending_.valid()){
   // Breadth-first siblings, limited work per batch. A parent survives until all children exist.
   std::vector<Tile> missing;for(auto t:hierarchy)if(!cache_.contains(t.id)){missing.push_back(t);if(missing.size()==4)break;}
   if(!missing.empty())pending_=std::async(std::launch::async,[tiles=std::move(missing),r=cam.radiusM,seed=cam.seed,ocean=cam.ocean,dem=cam.dem]{
    std::vector<HeightTile> result;result.reserve(tiles.size());for(auto t:tiles)result.push_back(buildHeightTile(t,r,seed,ocean,dem.get()));return result;
   });
  }
  return !active_.empty();
 }catch(const std::exception& e){failed_=true;TraceLog(LOG_WARNING,"GPU height cache failed: %s; CPU terrain retained",e.what());return false;}
}
void HeightGpu::render(const SurfaceCamera& cam,double scale,Material material,PlanetShaders& shaders){
 // Raylib binds atlas as an extra material texture, so it remains bound across DrawMesh.
 auto saved=material.maps[MATERIAL_MAP_METALNESS].texture;
 auto savedColor=material.maps[MATERIAL_MAP_NORMAL].texture;material.maps[MATERIAL_MAP_NORMAL].texture=colors_.texture();
 material.maps[MATERIAL_MAP_METALNESS].texture=atlas_;
 for(auto t:active_){
  auto& p=cache_.at(t.id);auto& h=p.tile;Vec d=(h.origin-cam.position)*scale;
  Matrix transform=MatrixIdentity();transform.m0=transform.m5=transform.m10=float(scale);
  transform.m12=float(d.x);transform.m13=float(d.y);transform.m14=float(d.z);
  shaders.patch(h.origin,cam.position,cam.radiusM,t.size*cam.radiusM/heightResolution);shaders.heightPatch(h,p.slot);shaders.colorPatch(colors_.lookup(t,colors_.modelPages()?-1.:std::log2(std::max(1.,double(shaders.surfaceMap().width)/512.))));
  DrawMesh(grid_,material,transform);
 }
 material.maps[MATERIAL_MAP_METALNESS].texture=saved;material.maps[MATERIAL_MAP_NORMAL].texture=savedColor;
}
}
