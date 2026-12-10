#include "atlas/color_gpu.hpp"
#include "rlgl.h"
#include <chrono>
#include <fstream>
namespace ua {
void ColorGpu::reset(){
 if(pending_.valid()){try{(void)pending_.get();}catch(...){}}
 if(atlas_.id)UnloadTexture(atlas_);
 atlas_={};source_.clear();cache_.clear();failed_.clear();free_.clear();columns_=budget_=0;depth_=-1;frame_=0;
}
bool ColorGpu::upload(const Page& p){
 if(p.bytes.size()!=colorPageBytes||free_.empty())return false;
 int slot=free_.back();free_.pop_back();
 UpdateTextureRec(atlas_,{float(slot%columns_*colorSide),float(slot/columns_*colorSide),float(colorSide),float(colorSide)},p.bytes.data());
 cache_[p.tile.id]={slot,frame_};return true;
}
void ColorGpu::prepare(const std::filesystem::path& source,int mib,const SurfaceCamera& camera,const std::vector<Tile>& active){
 if(source!=source_||mib!=budget_){
  reset();source_=source;budget_=mib;if(source.empty())return;
  std::ifstream index(source/"index.txt");std::string magic;int width=0,height=0;
  if(!(index>>magic>>depth_>>width>>height)||magic!="UA-COLOR-1"||depth_<0||depth_>6||width<256||height<128){depth_=-1;return;}
  columns_=colorAtlasColumns(mib);int side=columns_*colorSide;
  atlas_={rlLoadTexture(nullptr,side,side,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1),side,side,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
  if(!atlas_.id){columns_=0;depth_=-1;TraceLog(LOG_WARNING,"Surface color atlas unavailable; global map retained");return;}
  SetTextureFilter(atlas_,TEXTURE_FILTER_BILINEAR);SetTextureWrap(atlas_,TEXTURE_WRAP_CLAMP);
  for(int i=columns_*columns_-1;i>=0;--i)free_.push_back(i);
  TraceLog(LOG_INFO,"Virtual surface color: %dx%d source, LOD %d, %d slots, %.2f MiB",width,height,depth_,columns_*columns_,double(bytes())/1048576.);
 }
 if(!atlas_.id)return;
 ++frame_;
 std::unordered_map<std::uint64_t,Tile> unique;
 for(auto t:active){t=colorAncestor(t,depth_);for(;;){unique.emplace(t.id,t);if(!t.depth)break;t=parentTile(t);}}
 std::vector<Tile> wanted;for(auto& [id,t]:unique)wanted.push_back(t);
 Vec observer=camera.position/camera.radiusM;
 std::sort(wanted.begin(),wanted.end(),[&](Tile a,Tile b){
  if(a.depth!=b.depth)return a.depth<b.depth;
  auto distance=[&](Tile t){return (cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5)-observer).length();};
  double x=distance(a),y=distance(b);return x==y?a.id<b.id:x<y;
 });
 if(wanted.size()>std::size_t(columns_*columns_))wanted.resize(columns_*columns_);
 std::unordered_set<std::uint64_t> needed;for(auto t:wanted){needed.insert(t.id);if(cache_.contains(t.id))cache_.at(t.id).used=frame_;}
 auto room=[&]{
  if(!free_.empty())return true;auto old=cache_.end();
  for(auto it=cache_.begin();it!=cache_.end();++it)if(!needed.contains(it->first)&&(old==cache_.end()||it->second.used<old->second.used))old=it;
  if(old==cache_.end())return false;free_.push_back(old->second.slot);cache_.erase(old);return true;
 };
 if(pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
  try{for(auto& p:pending_.get()){if(p.bytes.size()!=colorPageBytes){failed_.insert(p.tile.id);continue;}if(needed.contains(p.tile.id)&&!cache_.contains(p.tile.id)&&room())upload(p);}}
  catch(const std::exception& e){TraceLog(LOG_WARNING,"Surface page worker: %s",e.what());}
 }
 if(!pending_.valid()){
  std::vector<Tile> missing;for(auto t:wanted)if(!cache_.contains(t.id)&&!failed_.contains(t.id)){missing.push_back(t);if(missing.size()==4)break;}
  if(!missing.empty())pending_=std::async(std::launch::async,[source=source_,tiles=std::move(missing)]{
   std::vector<Page> result;
   for(auto t:tiles){
    Page p{t,{}};std::ifstream in(source/(std::to_string(t.id)+".rgba"),std::ios::binary|std::ios::ate);
    if(in&&in.tellg()==std::streamoff(colorPageBytes)){p.bytes.resize(colorPageBytes);in.seekg(0);if(!in.read(reinterpret_cast<char*>(p.bytes.data()),std::streamsize(p.bytes.size())))p.bytes.clear();}
    result.push_back(std::move(p));
   }return result;
  });
 }
}
std::optional<std::array<float,4>> ColorGpu::lookup(Tile geometry)const{
 if(!atlas_.id)return {};
 Tile t=colorAncestor(geometry,depth_);
 for(;;){auto it=cache_.find(t.id);if(it!=cache_.end())return colorPageTransform(geometry,t,it->second.slot,columns_);if(!t.depth)break;t=parentTile(t);}
 return {};
}
}
