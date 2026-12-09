#pragma once
#include "atlas/core.hpp"
namespace ua {
inline constexpr double criticalImpact=5.196152422706632, solarMassKm=1.476625;
struct BlackHoleScales {double horizon,photonSphere,isco,criticalImpactKm;};
BlackHoleScales blackHoleScales(double solarMasses);
double impactParameter(double r,double angle);
double shadowAngle(double r);
struct Geodesic {double u,v;};
Geodesic geodesicStep(Geodesic q,double h);
enum class RayOutcome {captured,escaped,unresolved};
struct RayTrace {RayOutcome outcome;double phi;};
RayTrace traceRay(double r,double angle,double step=.005,int maxSteps=8000);
struct BlackHoleView {
 int massPreset=1,quality=1;
 double radius=32,inclination=72*pi/180,brightness=1.2,time=0;
 bool lensing=true,disk=true,motion=true,shift=true;
 double mass()const;
 const char* name()const;
};
}
