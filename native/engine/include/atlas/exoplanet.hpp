#pragma once
#include "atlas/core.hpp"
#include "atlas/solar.hpp"
#include <algorithm>
#include <cstdint>
namespace ua {
// PSCompPars reports orbital elements but generally no unique spatial orientation
// or orbital epoch. Use a deterministic illustrative phase and node in the sky plane.
inline Vec exoplanetOrbitOffset(const Object& planet,double E){
 if(!(planet.orbitAu>0))return {};
 const double e=std::clamp(planet.eccentricity,0.,.999999);
 const double a=planet.orbitAu/pcAu;
 Vec normal=planet.position.unit(),right=Vec{0,1,0}.cross(normal).unit();
 if(right.length()==0)right={1,0,0};
 Vec up=normal.cross(right).unit();
 const double incl=std::max(0.,planet.inclinationDeg)*pi/180;
 return right*(a*(std::cos(E)-e))+(up*std::cos(incl)+normal*std::sin(incl))*(a*std::sqrt(1-e*e)*std::sin(E));
}
inline Vec exoplanetOffsetAt(const Object& planet,double jd){
 std::uint32_t seed=2166136261u;
 for(unsigned char c:planet.id){seed^=c;seed*=16777619u;}
 double phase=2*pi*double(seed)/4294967296.;
 if(planet.periodDays>0)phase+=2*pi*std::remainder(jd-j2000,planet.periodDays)/planet.periodDays;
 phase=std::remainder(phase,2*pi);
 const double e=std::clamp(planet.eccentricity,0.,.999999);
 double lo=-pi,hi=pi;
 for(int i=0;i<48;++i){double mid=(lo+hi)*.5;if(mid-e*std::sin(mid)<phase)lo=mid;else hi=mid;}
 return exoplanetOrbitOffset(planet,(lo+hi)*.5);
}
inline Vec exoplanetPosition(const Object& planet,double jd){return planet.position+exoplanetOffsetAt(planet,jd);}
}
