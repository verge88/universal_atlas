#pragma once
#include "atlas/core.hpp"
#include <functional>
namespace ua {
// Heights are normalized by radius; runoff is in equatorial-cell equivalents.
struct HydroCell {
 double initial{},bed{},spill{},runoff{},area{},rain{};
 int downstream=-1,basin=-1,rank=-1;
};
struct HydroSample {
 double bedDelta{},lakeLevel{},lakeMask{},river{},riverDepth{},runoff{};
 int basin=-1;
};
class Hydrology {
 int w_,h_;
 bool wet_;
 std::vector<HydroCell> cells_;
 std::vector<Vec> directions_;
 int index(int x,int y)const;
 void route();
 public:
 Hydrology(int width,int height,bool wet,const std::function<double(Vec)>& elevation,const std::function<double(Vec)>& rainfall,int erosionSteps=3);
 int width()const{return w_;}
 int height()const{return h_;}
 bool wet()const{return wet_;}
 const std::vector<HydroCell>& cells()const{return cells_;}
 Vec direction(int i)const{return directions_.at(std::size_t(i));}
 HydroSample sample(Vec d)const;
};
}
