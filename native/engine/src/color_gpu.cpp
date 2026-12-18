#include "atlas/color_gpu.hpp"
#include "rlgl.h"
#include <chrono>
#include <fstream>
namespace ua {
void ColorGpu::reset(){
 if(pending_.valid()){try{(void)pending_.get();}catch(...){}}
 if(atlas_.id)UnloadTexture(atlas_);
 if(table_.id)UnloadTexture(table_);table_={};tableDirty_=true;++revision_;
 atlas_={};source_.clear();model_.reset();modelDepth_=-1;cache_.clear();failed_.clear();free_.clear();columns_=budget_=0;depth_=-1;frame_=0;
}
bool ColorGpu::upload(const Page& p){
 if(p.bytes.size()!=colorPageBytes||(model_&&p.material.size()!=colorPageBytes)||free_.empty())return false;
 int slot=free_.back();free_.pop_back();
 UpdateTextureRec(atlas_,{float(slot%columns_*colorSide),float(slot/columns_*colorSide),float(colorSide),float(colorSide)},p.bytes.data());
 if(model_)UpdateTextureRec(atlas_,{float(slot%columns_*colorSide),float((slot/columns_+columns_)*colorSide),float(colorSide),float(colorSide)},p.material.data());
 cache_[p.tile.id]={slot,frame_,p.tile};tableDirty_=true;++revision_;return true;
}
void ColorGpu::prepare(const std::filesystem::path& source,int mib,const SurfaceCamera& camera,const std::vector<Tile>& active){
 prepareObserver(source,mib,camera.position/camera.radiusM,active);
}
void ColorGpu::prepareObserver(const std::filesystem::path& source,int mib,Vec observer,const std::vector<Tile>& active){
 prepareImpl(source,mib,observer,active,{},-1);
}
void ColorGpu::prepareModel(const ExoSurface& model,int quality,int mib,Vec observer,const std::vector<Tile>& active){
 prepareImpl({},mib,observer,active,model,exoColorDepth(quality));
}
void ColorGpu::prepareImpl(const std::filesystem::path& source,int mib,Vec observer,const std::vector<Tile>& active,const std::optional<ExoSurface>& model,int modelDepth){
 bool sameModel=model.has_value()==model_.has_value()&&(!model||(model->seed==model_->seed&&model->biome==model_->biome&&model->radiusM==model_->radiusM));
 if(source!=source_||mib!=budget_||!sameModel||modelDepth!=modelDepth_){
  reset();source_=source;budget_=mib;model_=model;modelDepth_=modelDepth;if(source.empty()&&!model)return;
  int width=0,height=0;
  if(model){depth_=modelDepth;width=height=colorResolution*(1<<depth_);}
  else{std::ifstream index(source/"index.txt");std::string magic;
   if(!(index>>magic>>depth_>>width>>height)||magic!="UA-COLOR-1"||depth_<0||depth_>7||width<256||height<128){depth_=-1;return;}}

  columns_=colorAtlasColumns(mib,bool(model));int side=columns_*colorSide,atlasHeight=side*(model?2:1);
  atlas_={rlLoadTexture(nullptr,side,atlasHeight,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1),side,atlasHeight,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
  if(!atlas_.id){columns_=0;depth_=-1;TraceLog(LOG_WARNING,"Surface color atlas unavailable; global map retained");return;}
  SetTextureFilter(atlas_,TEXTURE_FILTER_BILINEAR);SetTextureWrap(atlas_,TEXTURE_WRAP_CLAMP);
  for(int i=columns_*columns_-1;i>=0;--i)free_.push_back(i);
  TraceLog(LOG_INFO,"Virtual surface color: %dx%d source, LOD %d, %d slots, %.2f MiB",width,height,depth_,columns_*columns_,double(bytes())/1048576.);
 }
 if(!atlas_.id)return;
 ++frame_;
 std::unordered_map<std::uint64_t,Tile> unique;
 for(auto t:active){t=colorAncestor(t,depth_);for(;;){unique.emplace(t.id,t);if(!t.depth)break;t=parentTile(t);}}
 if(model_)for(int f=0;f<6;++f)unique.emplace(std::uint64_t(f+1),Tile{f,0,-1.,-1.,2.,std::uint64_t(f+1)});
 std::vector<Tile> wanted;for(auto& [id,t]:unique)wanted.push_back(t);
 std::sort(wanted.begin(),wanted.end(),[&](Tile a,Tile b){
  if(a.depth!=b.depth)return a.depth<b.depth;
  auto distance=[&](Tile t){return (cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5)-observer).length();};
  double x=distance(a),y=distance(b);return x==y?a.id<b.id:x<y;
 });
 if(model_&&wanted.size()>std::size_t(columns_*columns_)){
  // Reserve roots, then full chains for the nearest visible patches.
  // This avoids exhausting the cache on shallow ancestors before any
  // high-resolution pages can become resident.
  std::unordered_map<std::uint64_t,Tile> chosen;
  for(int f=0;f<6;++f)chosen.emplace(std::uint64_t(f+1),Tile{f,0,-1.,-1.,2.,std::uint64_t(f+1)});
  std::vector<Tile> leaves=active;
  auto distance=[&](Tile t){return (cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5)-observer).length();};
  std::sort(leaves.begin(),leaves.end(),[&](Tile a,Tile b){double x=distance(a),y=distance(b);return x==y?a.id<b.id:x<y;});
  for(auto t:leaves){
   std::vector<Tile> chain;t=colorAncestor(t,depth_);
   while(!chosen.contains(t.id)){chain.push_back(t);if(!t.depth)break;t=parentTile(t);}
   if(chosen.size()+chain.size()>std::size_t(columns_*columns_))continue;
   for(auto node:chain)chosen.emplace(node.id,node);
  }
  wanted.clear();for(auto& [id,t]:chosen)wanted.push_back(t);
  std::sort(wanted.begin(),wanted.end(),[&](Tile a,Tile b){if(a.depth!=b.depth)return a.depth<b.depth;double x=distance(a),y=distance(b);return x==y?a.id<b.id:x<y;});
 }else if(wanted.size()>std::size_t(columns_*columns_))wanted.resize(columns_*columns_);
 std::unordered_set<std::uint64_t> needed;for(auto t:wanted){needed.insert(t.id);if(cache_.contains(t.id))cache_.at(t.id).used=frame_;}
 auto room=[&]{
  if(!free_.empty())return true;auto old=cache_.end();
  for(auto it=cache_.begin();it!=cache_.end();++it)if(!needed.contains(it->first)&&(old==cache_.end()||it->second.used<old->second.used))old=it;
  if(old==cache_.end())return false;free_.push_back(old->second.slot);cache_.erase(old);tableDirty_=true;++revision_;return true;
 };
 if(pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
  try{for(auto& p:pending_.get()){if(p.bytes.size()!=colorPageBytes){failed_.insert(p.tile.id);continue;}if(needed.contains(p.tile.id)&&!cache_.contains(p.tile.id)&&room())upload(p);}}
  catch(const std::exception& e){TraceLog(LOG_WARNING,"Surface page worker: %s",e.what());}
 }
 if(!pending_.valid()){
  std::vector<Tile> missing;for(auto t:wanted)if(!cache_.contains(t.id)&&!failed_.contains(t.id)){missing.push_back(t);if(missing.size()==4)break;}
  if(!missing.empty())pending_=std::async(std::launch::async,[source=source_,model=model_,tiles=std::move(missing)]{
   std::vector<Page> result;
   for(auto t:tiles){
    Page p{t,{}};if(model){p.bytes=exoColorPage(*model,t);p.material=exoMaterialPage(*model,t);result.push_back(std::move(p));continue;}std::ifstream in(source/(std::to_string(t.id)+".rgba"),std::ios::binary|std::ios::ate);
    if(in&&in.tellg()==std::streamoff(colorPageBytes)){p.bytes.resize(colorPageBytes);in.seekg(0);if(!in.read(reinterpret_cast<char*>(p.bytes.data()),std::streamsize(p.bytes.size())))p.bytes.clear();}
    result.push_back(std::move(p));
   }return result;
  });
 }
}
// Compact RGBA8 indirection pyramid: R/G = physical slot coordinates,
 // B = resident depth, A = validity. Each requested level inherits its
 // nearest resident ancestor. Rebuild only when residency changes.
Texture2D ColorGpu::pageTable(){
 if(!atlas_.id||depth_<0)return {};
 if(table_.id&&!tableDirty_)return table_;
 if(model_){
  std::vector<unsigned char> data(sparseColorSlots*8,0);
  for(auto& [id,r]:cache_)if(!sparseColorInsert(data,r.tile,r.slot,columns_))return {};
  if(!table_.id){Image image{data.data(),int(sparseColorWidth),int(sparseColorHeight),1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};table_=LoadTextureFromImage(image);if(table_.id){SetTextureFilter(table_,TEXTURE_FILTER_POINT);SetTextureWrap(table_,TEXTURE_WRAP_CLAMP);}}
  else UpdateTexture(table_,data.data());tableDirty_=!table_.id;return table_;
 }
 int side=1<<depth_,height=6*(2*side-1);
 std::vector<unsigned char> data(std::size_t(side)*height*4,0);
 auto cell=[&](int face,int level,int x,int y){return data.data()+4*(std::size_t(colorPageTableRow(face,level,y,depth_))*side+x);};
 for(int level=0;level<=depth_;++level){
  int n=1<<level;
  if(level>0)for(int face=0;face<6;++face)for(int y=0;y<n;++y)for(int x=0;x<n;++x)
   std::copy_n(cell(face,level-1,x/2,y/2),4,cell(face,level,x,y));
  for(const auto& [id,r]:cache_){
   const auto& t=r.tile;if(t.depth!=level)continue;
   int x=std::clamp(int(std::lround((t.u+1.)*.5*n)),0,n-1),y=std::clamp(int(std::lround((t.v+1.)*.5*n)),0,n-1);
   auto p=cell(t.face,level,x,y);
   p[0]=static_cast<unsigned char>(r.slot%columns_);p[1]=static_cast<unsigned char>(r.slot/columns_);p[2]=static_cast<unsigned char>(level);p[3]=255;
  }
 }
 if(!table_.id){
  Image image{data.data(),side,height,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
  table_=LoadTextureFromImage(image);
  if(table_.id){SetTextureFilter(table_,TEXTURE_FILTER_POINT);SetTextureWrap(table_,TEXTURE_WRAP_CLAMP);}
 }else UpdateTexture(table_,data.data());
 tableDirty_=!table_.id;return table_;
}
std::optional<std::array<float,4>> ColorGpu::lookup(Tile geometry,double exclusiveMinDepth)const{
 if(!atlas_.id)return {};
 Tile t=colorAncestor(geometry,depth_);
 for(;;){
  // A coarse resident page must never replace a sharper photographic map.
  if(t.depth<=exclusiveMinDepth)break;
  auto it=cache_.find(t.id);if(it!=cache_.end())return colorPageTransform(geometry,t,it->second.slot,columns_,bool(model_));
  if(!t.depth)break;t=parentTile(t);
 }
 return {};
}
}
