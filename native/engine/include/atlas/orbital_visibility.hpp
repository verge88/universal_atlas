#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <span>
namespace ua {
// Spheres represent the opaque photosphere/solid surface only, not rings or air.
struct OpaqueSphere {Vec center;double radius;};
// Work in local radius units and retain the actual near intersection in world units.
inline std::optional<double> opaqueRayHit(Vec observer,Vec ray,const OpaqueSphere& sphere){
 if(!(sphere.radius>0)||ray.length()==0)return {};
 Vec d=ray.unit(),q=(sphere.center-observer)/sphere.radius;
 double b=q.dot(d);Vec p=q-d*b;double h=1-p.dot(p);
 if(h<0||b<=0)return {};
 double t=b-std::sqrt(h);if(t<=0)t=b+std::sqrt(h);
 return t>0?std::optional<double>(t*sphere.radius):std::nullopt;
}
inline bool hiddenCenter(Vec observer,Vec target,std::span<const OpaqueSphere> blockers,double targetRadius=0.){
 Vec ray=target-observer;double distance=ray.length();
 if(!(distance>targetRadius))return false;
 for(const auto& sphere:blockers){
  auto hit=opaqueRayHit(observer,ray,sphere);
  if(hit&&*hit<distance-targetRadius)return true;
 }
 return false;
}
}
