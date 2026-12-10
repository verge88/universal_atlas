#pragma once
#include "atlas/core.hpp"
#include <algorithm>
namespace ua {
// Radius is expressed in the camera's world units, never marker pixels.
struct BodyBounds {double x0,y0,x1,y1;};
std::optional<BodyBounds> bodyBounds(Vec center,double radius,double w,double h);
double bodyFocusDistance(double radiusKm);
// Projected surface footprint controls synthetic detail and texture selection.
inline double planetDetailWeight(double pixelsPerRadius,double frequency){
 double x=std::clamp((pixelsPerRadius/frequency-1.6)/2.4,0.,1.);return x*x*(3.-2.*x);
}
inline int planetAtmosphereSamples(int quality){return quality<=0?8:quality==1?16:24;}
inline int planetCloudSamples(int quality){return quality<=0?3:quality==1?5:8;}
inline bool planetUltraMap(double pixelsPerRadius,int quality){return quality>=2&&pixelsPerRadius>=180.;}
inline constexpr double metresPerPc=auKm*pcAu*1000;
inline constexpr double terrainEnterRatio=1.30,terrainExitRatio=1.75;
double bodySpin(int id,double jd);
Vec spinVector(Vec p,double turns);
Vec worldToBody(Vec p,int id,double jd);
Vec bodyToWorld(Vec p,int id,double jd);
std::optional<double> approachFraction(Vec from,Vec to,double radius);

}
