#pragma once
#include "atlas/core.hpp"
#include <array>
namespace ua {
struct SplitPosition {std::array<float,3> hi,lo;};
inline SplitPosition splitPosition(Vec p){
 const std::array<double,3> a{p.x,p.y,p.z};SplitPosition s{};
 for(int i=0;i<3;++i){s.hi[i]=static_cast<float>(a[i]);s.lo[i]=static_cast<float>(a[i]-double(s.hi[i]));}return s;
}
inline Vec relativeFloat(SplitPosition a,SplitPosition b){
 return {double((a.hi[0]-b.hi[0])+(a.lo[0]-b.lo[0])),double((a.hi[1]-b.hi[1])+(a.lo[1]-b.lo[1])),double((a.hi[2]-b.hi[2])+(a.lo[2]-b.lo[2]))};
}
}
