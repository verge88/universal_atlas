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
inline constexpr int moonId=9,firstOuterMoon=10,lastSolarBody=14;
inline bool isLandable(int id){return (id>=1&&id<=4)||(id>=moonId&&id<=lastSolarBody);}
int satelliteParent(int id);
Vec satelliteRelative(int id,double jd);
inline constexpr double moonRadiusKm=1737.4;
Vec moonRelative(double jd);
Vec solarBodyPosition(int id,double jd);
struct SolarOrbitInfo {int parent{};double aAu{},e{},inclination{},periodDays{};};
SolarOrbitInfo solarOrbitInfo(int id,double jd);
double solarBodyRadius(int id);
const char* solarBodyName(int id);

}
