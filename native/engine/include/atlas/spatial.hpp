#pragma once
#include "atlas/core.hpp"
#include <array>
#include <cstddef>
#include <vector>
namespace ua {
bool isGaia(const Object& object);
bool inLayer(const Object& object,Mode mode,bool gaia,int filter=0);
struct SpatialSelection {
 std::vector<std::size_t> indices;
 std::size_t tiles{},culled{};
};
class SpatialIndex {
 struct Node {
  Vec center,boundsCenter,boundsHalf;
  double half{};
  std::array<int,8> children{};
  std::vector<std::size_t> sample;
  Node(){children.fill(-1);}
 };
 std::vector<Node> nodes_;
 std::array<int,14> roots_{};
 bool proceduralOnly_{},streaming_{};
 int build(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,Vec center,double half,int depth);
 public:
 explicit SpatialIndex(const std::vector<Object>& objects,bool proceduralOnly=false,std::size_t first=0,bool streaming=false);
 SpatialSelection select(const Camera& camera,Mode mode,bool gaia,int filter,int width,int height,
                         std::size_t budget=32768,double pixelThreshold=24)const;
 std::size_t nodeCount()const{return nodes_.size();}
};
SpatialSelection selectCombined(const SpatialIndex& observed,const SpatialIndex* generated,const Camera& camera,Mode mode,bool gaia,int filter,int width,int height,std::size_t budget);
}
