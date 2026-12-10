#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <cmath>
namespace ua {
// Visual context only: preserve the real catalog, but reduce photographic star
// dominance while the camera is inside the Solar System detail volume.
inline double solarContrastWeight(Vec cameraPc){
 double au=cameraPc.length()*pcAu;
 if(!std::isfinite(au))return 0.;
 if(au<=250.)return 1.;
 if(au>=500.)return 0.;
 double t=(500.-au)/250.;
 return t*t*(3.-2.*t);
}
inline double solarBackgroundExposureBias(Vec cameraPc,double maxDimEv){
 return -std::clamp(maxDimEv,0.,4.)*solarContrastWeight(cameraPc);
}
}
