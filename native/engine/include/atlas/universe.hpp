#pragma once
#include "atlas/core.hpp"
namespace ua {
// Fixed J2000 obliquity; all persistent world coordinates are equatorial parsecs.
inline constexpr double obliquity=23.43928*pi/180;
Vec eclipticToWorld(Vec au);
Vec worldToEcliptic(Vec pc);
double presetDistance(int preset);
bool solarDetail(Vec observer);
struct Flight {
 Vec from{},to{},target{};
 double elapsed{},duration=3;
 double finalSpeed=1;
 bool active=false;
 void start(const Camera& cam,Vec destination,Vec lookTarget,double speed,double seconds=3);
 void advance(Camera& cam,double dt);
 void cancel(){active=false;}
};
}
