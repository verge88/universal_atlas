#pragma once
#include "atlas/core.hpp"
#include <array>
namespace ua {
struct Planet {const char* name;double radiusKm;unsigned rgb;std::array<double,6> base,rate;};
extern const std::array<Planet,8> planets;
inline constexpr double j2000=2451545.,minJD=2378496.5,maxJD=2470172.49999;
double kepler(double m,double e);
Vec orbitPoint(const Planet& p,double jd,double eccentricAnomaly);
Vec planetPosition(const Planet& p,double jd);
inline constexpr int moonId=9;
inline constexpr double moonRadiusKm=1737.4;
Vec moonRelative(double jd);
Vec solarBodyPosition(int id,double jd);
double solarBodyRadius(int id);
const char* solarBodyName(int id);

}
