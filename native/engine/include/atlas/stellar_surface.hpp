#pragma once
#include "atlas/core.hpp"
#include "atlas/stellar.hpp"
#include <algorithm>
#include <cstdint>
namespace ua {
// Derived from the compatibility renderer in 3a6a4d5, now shared with
// deterministic CPU tests. All fields are visual and do not alter luminosity.
inline std::uint32_t stellarSeed(const Object& star){
 std::uint32_t seed=2166136261u;
 for(unsigned char ch:star.id){seed^=ch;seed*=16777619u;}
 return seed;
}
inline double smoothUnit(double x){
 x=std::clamp(x,0.,1.);
 return x*x*(3.-2.*x);
}
// Display-space approximations: sample small features only when the projected
// radius can resolve them, and soften the effect toward the foreshortened limb.
inline double stellarDetailWeight(double radiusPixels,double mu,double start,double end){
 return smoothUnit((radiusPixels*std::clamp(mu,.25,1.)-start)/(end-start));
}
inline double stellarLimbDarkening(double mu,double warm){
 double x=1.-std::clamp(mu,0.,1.);warm=std::clamp(warm,0.,1.);
 return 1.-std::lerp(.48,.62,warm)*x-std::lerp(.12,.16,warm)*x*x;
}
inline double stellarFaculaBoost(double mu){
 return .55+1.15*(1.-std::clamp(mu,0.,1.));
}
// Continuous illustrative profiles, NOT measured rotation periods or spectral classes.
struct StellarVisualProfile {double rotation,cellScale,magnetic;};
inline StellarVisualProfile stellarVisualProfile(const Object& star){
 double temperature=stellarTemperature(star),radius=estimatedRadiusPc(star)*pcAu*auKm/solarRadiusKm;
 if(!(temperature>0.&&radius>0.))return {1.,1.,1.};
 double giant=smoothUnit((std::log10(radius)-.45)/1.15);
 double compact=1.-smoothUnit((std::log10(radius)+1.8)/1.35);
 double hot=smoothUnit((temperature-7500.)/12500.);
 double cool=1.-smoothUnit((temperature-3000.)/2800.);
 return {std::clamp((1.+1.2*hot+1.6*compact)*(1.-.72*giant),.25,4.),
  std::clamp((1.-.67*giant)*(1.+.65*compact+.30*hot),.30,2.),
  std::clamp((1.+.55*cool)*(1.-.8*hot)*(1.-.8*compact),.05,1.6)};
}
// A bounded, optically thin visual wind shell (stellar-radius units).
// These are display scales, not a measured mass loss rate or wind velocity.
inline constexpr double windInnerRadius=1.28,windOuterRadius=2.4;
inline double stellarWindDensity(double r){
 if(r<=windInnerRadius||r>=windOuterRadius)return 0.;
 return smoothUnit((r-windInnerRadius)/.22)*(1.-smoothUnit((r-1.95)/.45))/(r*r);
}
inline double stellarWindSpeed(double r){
 return .12+.28*smoothUnit((r-windInnerRadius)/.85);
}
inline double stellarWindPhase(double r,double time){
 // Phase is advected outward; the time delay grows with radius.
 double x=std::max(0.,r-windInnerRadius);
 return time-(x/.4+1.5*(1.-std::exp(-x*3.)));
}
inline Vec stellarWindPoint(double latitude,double longitude,double r,double rotation){
 double a=longitude-.42*rotation*(r-windInnerRadius);
 return Vec{std::cos(latitude)*std::cos(a),std::sin(latitude),std::cos(latitude)*std::sin(a)}*r;
}
// Forward ray segment through a finite spherical shell, clipped at the
// photosphere. All inputs are in stellar radii; ray must have unit length.
struct StellarRaySegment {double start,end;};
inline std::optional<StellarRaySegment> stellarPlasmaSegment(Vec observer,Vec ray,double outer){
 double b=-observer.dot(ray),p2=std::max(0.,observer.dot(observer)-b*b);
 if(observer.length()<=1.||outer<=1.||p2>=outer*outer)return {};
 double chord=std::sqrt(outer*outer-p2),lo=std::max(0.,b-chord),hi=b+chord;
 if(p2<1.&&b>0.)hi=std::min(hi,b-std::sqrt(1.-p2));
 if(hi<=lo)return {};
 return StellarRaySegment{lo,hi};
}
inline int stellarPlasmaSamples(int quality){return 4+4*std::clamp(quality,0,2);}
inline double stellarFlareEnvelope(double phase){
 phase-=std::floor(phase);
 return smoothUnit(phase/.045)*(1.-smoothUnit((phase-.045)/.22));
}
// Approximate exposure target based on screen coverage, not physical irradiance.
inline double stellarInspectionExposure(double radiusPixels,double viewportHeight,double brightness){
 if(!(radiusPixels>0.&&viewportHeight>0.&&brightness>0.))return 0.;
 double coverage=radiusPixels/viewportHeight;
 return -std::clamp(std::log2(std::max(1.,brightness))*.55+.70,0.,1.5)*smoothUnit((coverage-.035)/.30);
}
// Visual solar-wind proxy at a planet; the animation clock is not physical time.
inline double solarWindActivity(double distanceAu,double time,double activity){
 double d=std::max(.1,distanceAu);
 double pulse=stellarFlareEnvelope((time-d*.65)*.055);
 return std::clamp(activity,0.,2.)*(.25+.75*pulse)/std::max(1.,std::sqrt(d));
}
struct MagnetosphereProfile {Vec axis;double strength,oval;};
inline MagnetosphereProfile planetMagnetosphere(int id){
 // Approximate illustrative dipole axes relative to the ecliptic, not IAU poles.
 switch(id){
 case 3:return {Vec{.19,.98,0.}.unit(),1.,.28};
 case 5:return {Vec{.17,.98,.08}.unit(),1.4,.22};
 case 6:return {Vec{.04,1.,0.}.unit(),1.1,.25};
 case 7:return {Vec{.85,.51,.12}.unit(),.75,.34};
 case 8:return {Vec{.67,.73,.11}.unit(),.7,.34};
 default:return {{0,1,0},0.,.28};
 }
}
inline Vec magnetospherePoint(Vec axis,Vec sun,double longitude,double theta,double shell,double wind){
 axis=axis.unit();sun=sun.unit();
 Vec right=axis.cross(Vec{0,0,1}).unit();
 if(right.length()<.1)right=axis.cross(Vec{1,0,0}).unit();
 Vec side=axis.cross(right).unit();
 Vec dir=axis*std::cos(theta)+(right*std::cos(longitude)+side*std::sin(longitude))*std::sin(theta);
 double r=shell*std::sin(theta)*std::sin(theta);
 double day=dir.dot(sun),pressure=std::clamp(wind,0.,2.);
 // Preserve the anchored near-surface field; compress the dayside and extend the tail.
 double taper=smoothUnit((r-1.)/.8);
 r*=1.+taper*(.42*std::max(0.,-day)-.22*std::max(0.,day))*(.5+.25*pressure);
 return dir*r;
}
inline double surfaceNoise(Vec p,std::uint32_t seed){
 const int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 const double u=smoothUnit(p.x-x),v=smoothUnit(p.y-y),w=smoothUnit(p.z-z);
 auto sample=[&](int i,int j,int k){
  std::uint32_t h=seed^(std::uint32_t(x+i)*73856093u)^(std::uint32_t(y+j)*19349663u)^(std::uint32_t(z+k)*83492791u);
  h=(h^(h>>16))*0x7feb352du;
  h=(h^(h>>15))*0x846ca68bu;
  return double(h>>16)/65535.;
 };
 auto slice=[&](int k){
  return std::lerp(std::lerp(sample(0,0,k),sample(1,0,k),u),
                   std::lerp(sample(0,1,k),sample(1,1,k),u),v);
 };
 return std::lerp(slice(0),slice(1),w);
}

// Smooth, seeded magnetic-region geometry in stellar-radius units.
struct Prominence {Vec radial,tangent;double span,height,pulse;};
inline Prominence stellarProminence(std::uint32_t seed,int index,double time){
 auto random=[&](unsigned channel){
  std::uint32_t h=seed^(std::uint32_t(index+1)*0x9e3779b9u)^(channel*0x85ebca6bu);
  h=(h^(h>>16))*0x7feb352du;h=(h^(h>>15))*0x846ca68bu;
  return double(h^(h>>16))/4294967295.;
 };
 double latitude=(random(1)-.5)*1.45;
 double longitude=2*pi*random(2)+.035*time*(1.-.24*std::sin(latitude)*std::sin(latitude));
 Vec radial{std::cos(latitude)*std::cos(longitude),std::sin(latitude),std::cos(latitude)*std::sin(longitude)};
 double span=.085+.12*random(3),phase=2*pi*random(4);
 return {radial,Vec{0,1,0}.cross(radial).unit(),span,
  span*(.72+.35*smoothUnit(.5+.5*std::sin(time*.55+phase))),
  .6+.4*smoothUnit(.5+.5*std::sin(time*1.1+phase))};
}
// Detached emission is represented as an expanding illustrative magnetic arch.
inline double stellarEjectionOpacity(double phase){
 phase-=std::floor(phase);
 return smoothUnit((phase-.035)/.055)*(1.-smoothUnit((phase-.13)/.21));
}
inline Prominence stellarEjection(Prominence loop,double phase){
 phase-=std::floor(phase);
 double expansion=smoothUnit((phase-.04)/.27);
 loop.span*=1.+.38*expansion;
 loop.height+=.36*expansion;
 return loop;
}
inline Vec prominencePoint(const Prominence& loop,double t){
 double x=loop.span*std::cos(pi*t);
 return loop.radial*(std::sqrt(std::max(0.,1.-x*x))+loop.height*std::sin(pi*t))+loop.tangent*x;
}
// Restrict these illustrative optically thin arcs to the limb, so no loop
// is painted through an opaque stellar disk. Observer and point are star-relative.
inline bool prominenceOffLimb(Vec observer,Vec point){
 Vec delta=point-observer;double distance=delta.length();
 if(!(distance>0.)||point.length()<1.-1e-10)return false;
 Vec ray=delta/distance;double along=-observer.dot(ray);
 if(along<=0.)return true;
 Vec closest=observer+ray*along;
 return closest.dot(closest)>1.00001;
}
inline double stellarSpotMask(double region){
 return .38*smoothUnit((region-.69)/.11)+.62*smoothUnit((region-.80)/.11);
}
struct PhotosphereSample {double lane,heat,spots,faculae;};
inline PhotosphereSample compatibilityPhotosphere(Vec normal,std::uint32_t seed,double time,double fine,double activity,double mu=1.,double micro=0.,double cellScale=1.){
 double angle=.035*time*(1.-.24*normal.y*normal.y),c=std::cos(angle),ss=std::sin(angle);
 Vec q{c*normal.x+ss*normal.z,normal.y,-ss*normal.x+c*normal.z};
 double flow=surfaceNoise(q*6.+Vec{time*.24,0.,0.},seed)-.5;
 Vec warped=q+Vec{flow*.037,flow*-.025,flow*.018};
 double cell=surfaceNoise(warped*(14.*cellScale)+Vec{0.,time*.65,0.},seed);
 double fineCell=surfaceNoise(warped*(38.*cellScale)+Vec{0.,0.,time*.93},seed^0x2479u);
 double lane=std::lerp(smoothUnit(std::abs(cell-.5)*8.),smoothUnit(std::abs(fineCell-.5)*9.),std::clamp(fine,0.,1.)*.65);
 double region=surfaceNoise(q*5.+Vec{time*.026,0.,0.},seed^0x37a2u);
 double spots=stellarSpotMask(region)*(.58+.42*surfaceNoise(q*23.,seed^0x5219u));
 double facula=smoothUnit((region-.56)*8.)*(1.-smoothUnit((region-.76)*9.));
 // A low-cost subgranular layer for large, genuinely resolved surfaces.
 double sub=0.;
 if(micro>0.)sub=(surfaceNoise(warped*(65.*cellScale)+Vec{time*.17,0.,time*.31},seed^0x913du)-.5)*.24*std::clamp(micro,0.,1.);
 double heat=std::clamp(.46+.68*lane+.22*cell-.36*spots*std::clamp(activity,0.,2.)+.12*facula*stellarFaculaBoost(mu)*std::clamp(activity,0.,2.)+sub,.17,1.55);
 return {lane,heat,spots,facula};
}
// Camera-space unit sphere. Only the antialiasing edge may be translucent.
struct PhotosphereHit {Vec normal;double mu,coverage;};
inline std::optional<PhotosphereHit> compatibilitySphereHit(Vec center,Vec ray,double footprint){
 double near=ray.dot(center);Vec p=ray*near-center;double impact=p.length();
 double width=std::max(1e-6,footprint);
 if(near<=0.||impact>=1.+width*.5)return {};
 double coverage=std::clamp((1.-impact)/width+.5,0.,1.);
 Vec n=(p-ray*std::sqrt(std::max(0.,1.-impact*impact))).unit();
 return PhotosphereHit{n,std::max(0.,-ray.dot(n)),coverage};
}
}
