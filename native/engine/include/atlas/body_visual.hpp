#pragma once
#include "atlas/core.hpp"
namespace ua {
// Radius is expressed in the camera's world units, never marker pixels.
struct BodyBounds {double x0,y0,x1,y1;};
std::optional<BodyBounds> bodyBounds(Vec center,double radius,double w,double h);
double bodyFocusDistance(double radiusKm);
inline constexpr double metresPerPc=auKm*pcAu*1000;
inline constexpr double terrainEnterRatio=1.30,terrainExitRatio=1.75;
double bodySpin(int id,double jd);
Vec spinVector(Vec p,double turns);
Vec worldToBody(Vec p,int id,double jd);
Vec bodyToWorld(Vec p,int id,double jd);
std::optional<double> approachFraction(Vec from,Vec to,double radius);

}
