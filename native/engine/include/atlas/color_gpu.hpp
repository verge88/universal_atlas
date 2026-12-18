#pragma once
#include "atlas/surface_pages.hpp"
#include "atlas/exo_surface.hpp"
#include "raylib.h"
#include <future>
#include <unordered_map>
#include <unordered_set>
namespace ua {
class ColorGpu {
 struct Resident {int slot;std::uint64_t used;Tile tile;};
 struct Page {Tile tile;std::vector<unsigned char> bytes,material;};
 Texture2D atlas_{},table_{};
 bool tableDirty_=true;
 std::filesystem::path source_;
 std::optional<ExoSurface> model_;
 int modelDepth_=-1;
 void prepareImpl(const std::filesystem::path&,int,Vec,const std::vector<Tile>&,const std::optional<ExoSurface>&,int);
 std::unordered_map<std::uint64_t,Resident> cache_;
 std::unordered_set<std::uint64_t> failed_;
 std::vector<int> free_;
 std::future<std::vector<Page>> pending_;
 std::uint64_t frame_=0,revision_=0;
 int columns_=0,budget_=0,depth_=-1;
 bool upload(const Page& page);
 public:
 ColorGpu()=default;
 ~ColorGpu(){reset();}
 ColorGpu(const ColorGpu&)=delete;
 ColorGpu& operator=(const ColorGpu&)=delete;
 void reset();
 void prepare(const std::filesystem::path& source,int mib,const SurfaceCamera& camera,const std::vector<Tile>& active);
 void prepareObserver(const std::filesystem::path& source,int mib,Vec observer,const std::vector<Tile>& active);
 void prepareModel(const ExoSurface& model,int quality,int mib,Vec observer,const std::vector<Tile>& active);
 Texture2D pageTable();
 bool modelPages()const{return model_.has_value();}
 bool rootsReady()const{for(std::uint64_t id=1;id<=6;++id)if(!cache_.contains(id))return false;return true;}
 int depth()const{return depth_;}
 std::uint64_t revision()const{return revision_;}
 int columns()const{return columns_;}
 std::optional<std::array<float,4>> lookup(Tile geometry,double exclusiveMinDepth=-1.)const;
 Texture2D texture()const{return atlas_;}
 std::size_t cached()const{return cache_.size();}
 std::size_t bytes()const{return std::size_t(columns_)*columns_*colorPageBytes*(model_?2:1);}
};
}
