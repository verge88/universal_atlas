#pragma once
#include "atlas/deep_space.hpp"
#include <functional>
namespace ua {
struct GalaxyProfile {
 DeepKind kind=DeepKind::spiral;
 double radiusPc=15000;
 std::uint64_t population=100000000000ULL;
 double photoFovDeg=0;
};
GalaxyProfile galaxyProfile(std::string_view id);
GalaxyProfile galaxyProfile(const Object& galaxy);
class GalaxyPopulation {
 struct Cell {Vec center;std::uint64_t begin,count;};
 std::vector<Cell> cells_;
 GalaxyProfile profile_{};
 std::uint32_t seed_{};
 Object makeStar(std::uint64_t id,Vec center,double half)const;
 public:
 void reset(GalaxyProfile profile,std::uint32_t seed,const std::function<double(Vec)>& imageDensity={});
 std::uint64_t size()const{return cells_.empty()?0:profile_.population;}
 Object star(std::uint64_t id)const;
 std::vector<Object> nearby(Vec observerPc,std::size_t budget)const;
};
}
