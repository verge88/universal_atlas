#pragma once
#include "atlas/core.hpp"
#include <algorithm>
namespace ua {
// Local positions are metres in a body-fixed frame. No navigation mode or
// artificial atmospheric boundary; only the solid/water surface constrains flight.
inline constexpr double resolvedPlanetRatio=128.;
inline bool resolvedPlanet(double distance,double radius){return radius>0&&distance>0&&distance<=radius*resolvedPlanetRatio;}
inline double planetFlightSpeed(double altitude){return std::clamp(std::max(2.,altitude)*.85,1.7,1e12);}
template<class Ground> Vec constrainPlanetFlight(Vec from,Vec to,double radius,Ground ground){
 if(!(radius>0))return to;
 // Prevent a fast chord from tunnelling through the body. The conservative
 // inner sphere is only used for long steps; normal flight follows the DEM.
 Vec delta=to-from;double len2=delta.dot(delta);
 if(len2>0&&delta.length()>radius*.01){
  double t=std::clamp(-from.dot(delta)/len2,0.,1.);
  if((from+delta*t).length()<radius*.994){double b=from.dot(delta),disc=b*b-len2*(from.dot(from)-radius*radius*1.006*1.006);
   if(disc>=0){double entry=(-b-std::sqrt(disc))/len2;if(entry>=0&&entry<=1)to=from+delta*entry;else to=from;}
   else to=from;
  }
 }
 Vec d=to.unit();if(d.length()==0)d=from.unit();if(d.length()==0)d={1,0,0};
 return d*std::max(to.length(),ground(d)+2.);
}
inline double radialFlightStep(double distance,double target,double dt){
 double error=target-distance;
 double step=std::max(3.,std::abs(error)*1.5)*std::clamp(dt,0.,.1);
 return std::abs(error)<=step?target:distance+std::copysign(step,error);
}
}
