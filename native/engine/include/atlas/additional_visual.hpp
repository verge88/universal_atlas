#pragma once
#include "atlas/core.hpp"
namespace ua {
// Illustrative extents only, not measured 3D reconstructions.
inline double illustrationRadiusPc(const Object& o){
 if(o.extentPc>0)return o.extentPc;
 if(o.kind==Kind::galaxy)return 10000.;
 if(o.kind==Kind::galaxyCluster)return 1000000.;
 if(o.kind==Kind::cluster)return 15.;
 if(o.kind!=Kind::nebula)return 0.;
 if(o.id=="M42")return 5.;
 if(o.id=="M8")return 15.;
 if(o.id=="M57")return .5;
 if(o.id=="M1")return 2.;
 return 3.;
}
}
