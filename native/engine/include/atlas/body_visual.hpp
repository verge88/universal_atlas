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
inline bool planetUltraMap(double pixelsPerRadius,int quality){return quality>=2?pixelsPerRadius>=180.:quality==1&&pixelsPerRadius>=360.;}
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
// Linear luminance-preserving display transform, before sRGB encoding.
inline Vec planetTone(Vec c){
 c={std::max(0.,c.x),std::max(0.,c.y),std::max(0.,c.z)};
 double y=c.dot({.2126,.7152,.0722}),mapped=1.-std::exp(-std::min(y,80.)*1.6);
 Vec rgb=c*(y>1e-5?mapped/y:1.6);
 double peak=std::max({rgb.x,rgb.y,rgb.z});
 if(peak>1.){double k=std::clamp((1.-mapped)/std::max(1e-6,peak-mapped),0.,1.);rgb=Vec{mapped,mapped,mapped}*(1.-k)+rgb*k;}
 return {std::clamp(rgb.x,0.,1.),std::clamp(rgb.y,0.,1.),std::clamp(rgb.z,0.,1.)};
}
// Upper emission shell is independent of inspection lighting; Earth airglow remains with aurora disabled.
inline double planetEmissionTop(int id,bool atmosphere,double auroraStrength){
 if(!atmosphere)return 0.;
 if(id==3)return .060;
 return auroraStrength>0.?.025:0.;
}
inline double planetEmissionBand(double altitude,double center,double width){double x=(altitude-center)/width;return std::exp(-x*x);}
// Shared visual policy. Physical reflected-light transport is independent.
inline double planetInspectionLevel(int id){return id<=0?0.:id==3?.020:id==4?.015:id>=2&&id<=8?.014:.008;}
inline double planetNightMask(double mu,double lo=-.16,double hi=0.){
 double x=std::clamp((mu-lo)/(hi-lo),0.,1.);return 1.-x*x*(3.-2.*x);
}
inline double planetCityRadiance(double peak,double mu){
 return .12*std::pow(std::clamp((peak-.025)/.975,0.,1.),1.6)*planetNightMask(mu,-.18,-.035);
}
inline double planetTwilightSky(double mu,double H,double thickness){
 if(!(H>0.&&thickness>0.))return 0.;
 auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);};
 if(mu>=0.)return .42+.58*smooth(mu/.35);
 double h=1./std::sqrt(std::max(1e-6,1.-mu*mu))-1.;
 return .42*std::exp(-h/std::max(H*.85,1e-6))*(1.-smooth((h-thickness*.65)/(thickness*.35)));
}
// Reference orbital photometry equations; GLSL mirrors these functions.
inline double planetSolarIncidence(double mu,double angularRadius){
 double a=std::max(angularRadius,1e-5);
 if(mu>=a)return mu;
 if(mu<=-a)return 0.;
 double x=std::clamp(mu/a,-1.,1.),s=std::sqrt(std::max(0.,1.-x*x));
 return std::max(0.,a*(x*(std::acos(-x)+x*s)+(2./3.)*s*s*s)/pi);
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
// Rotate between equatorial and body-fixed axes without changing the units.
// Local positions stay in parsecs until explicitly converted to metres.
Vec worldToBody(Vec p,int id,double jd);
Vec bodyToWorld(Vec p,int id,double jd);
std::optional<double> approachFraction(Vec from,Vec to,double radius);
// Preserve the globe until genuinely close. Navigation acquires a local
// frame much earlier, independently of the visible rendering transition.
inline bool solarTerrainVisible(double distance,double radius){
 return radius>0.&&distance>0.&&distance<=radius*terrainExitRatio;
}
// Clamp a swept step outside opaque models, including irregular shapes.
// A restored observer inside the guard can still move back out.
inline Vec guardOpaqueApproach(Vec from,Vec to,double radius){
 if(!(radius>0.))return to;
 if(from.length()>=radius){
  if(auto t=approachFraction(from,to,radius);t&&(*t>0.||from.dot(to-from)<0.)){
   Vec entry=from+(to-from)*(*t);
   if(entry.length()>0.)return entry.unit()*radius;
  }
 }
 if(to.length()<radius){
  Vec direction=to.unit();if(direction.length()==0.)direction=from.unit();
  if(direction.length()==0.)direction={1,0,0};
  return direction*radius;
 }
 return to;
}

}
