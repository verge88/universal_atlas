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
 double x=std::clamp((pixelsPerRadius/frequency-2.5)/2.5,0.,1.);return x*x*(3.-2.*x);
}
inline int planetAtmosphereSamples(int quality){return quality<=0?8:quality==1?16:24;}
inline int planetCloudSamples(int quality){return quality<=0?3:quality==1?5:8;}
inline bool planetUltraMap(double pixelsPerRadius,int quality){return quality>=2&&pixelsPerRadius>=180.;}
// Positive forward segment of a shell's outer sphere, clipped by the surface.
// b is ray dot center, impact2 is squared distance to the ray line.
struct PlanetRayInterval {double begin,end;};
inline std::optional<PlanetRayInterval> planetRayInterval(double b,double impact2,double radius,double limit){
 double h=radius*radius-impact2;
 if(h<0.)return {};
 double lo=std::max(0.,b-std::sqrt(h)),hi=std::min(limit,b+std::sqrt(h));
 if(hi<=lo)return {};
 return PlanetRayInterval{lo,hi};
}
// Conservative forward interval containing the first displaced surface
// intersection. If the inner sphere is missed, retain the entire outer chord.
inline std::optional<PlanetRayInterval> planetReliefInterval(double b,double impact2,double minHeight,double maxHeight){
 double outer=1.+maxHeight,inner=1.+minHeight;
 if(inner<=0.||outer<inner)return {};
 auto range=planetRayInterval(b,impact2,outer,1e30);
 if(!range)return {};
 double h=inner*inner-impact2;
 if(h>=0.&&b-std::sqrt(h)>range->begin)range->end=std::min(range->end,b-std::sqrt(h));
 return range;
}
inline double planetReliefRoughness(int id){return id==4?.84:id==9?.92:.78;}
// Reference orbital photometry equations; GLSL mirrors these functions.
inline double planetSolarIncidence(double mu,double angularRadius){
 double a=std::max(angularRadius,1e-5),x=std::clamp((mu+a)/(2.*a),0.,1.);
 return mu>=a?mu:mu<=-a?0.:a*x*x;
}
inline double planetLunarLambert(double mu0,double mu,double weight){
 mu0=std::max(0.,mu0);
 return (1.-weight)*mu0+weight*2.*mu0/std::max(.015,mu0+std::max(0.,mu));
}
inline double planetAirMass(double mu,double H){
 double c=std::max(mu,0.);
 return 2./std::max(.001,c+std::sqrt(c*c+2.*std::max(H,1e-6)));
}
inline constexpr double earthCloudBase=.00035,earthCloudTop=.0028;
inline double earthCloudVertical(double altitude){
 auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);};
 return smooth((altitude-earthCloudBase)/.00055)*(1.-smooth((altitude-.0017)/(earthCloudTop-.0017)));
}
inline constexpr double metresPerPc=auKm*pcAu*1000;
inline constexpr double terrainEnterRatio=1.30,terrainExitRatio=1.75;
double bodySpin(int id,double jd);
Vec spinVector(Vec p,double turns);
Vec worldToBody(Vec p,int id,double jd);
Vec bodyToWorld(Vec p,int id,double jd);
std::optional<double> approachFraction(Vec from,Vec to,double radius);

}
