#pragma once
#include "atlas/core.hpp"
#include "atlas/stellar.hpp"
#include "third_party/FastNoiseLite.h"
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
// Match a resolved CPU texture to the projected disk, within a quality-specific
// memory/work budget. Quantizing sizes avoids reallocating for each pixel of zoom.
inline int stellarSurfaceResolution(double diameter,int quality){
 constexpr int caps[]={384,1024,2048};
 int cap=caps[std::clamp(quality,0,2)];
 double requested=std::clamp(diameter,128.,double(cap));
 int size=128;
 while(size<requested&&size<cap)size=std::min(cap,size+128);
 return size;
}
inline double stellarFrequencyWeight(double radiusPixels,double frequency,double mu){
 // A feature should span multiple pixels; fade before Nyquist, especially at the limb.
 return smoothUnit((radiusPixels*std::clamp(mu,.05,1.)/frequency-1.6)/2.4);
}
// A ray differential gives the actual surface footprint even when the
// photosphere fills the viewport. The intersection distance is in star radii.
inline Vec stellarNormalDifferential(Vec ray,Vec normal,Vec rayStep,double hitDistance){
 double denom=std::min(-1e-5,normal.dot(ray));
 return (rayStep-ray*(normal.dot(rayStep)/denom))*std::max(0.,hitDistance);
}
inline double stellarLocalRadius(Vec ray,Vec normal,double hitDistance,double focal,double pixelStepX=1.,double pixelStepY=1.){
 double inv=ray.z/std::max(1.,focal);
 Vec dx=(Vec{1,0,0}-ray*ray.x)*(inv*pixelStepX);
 Vec dy=(Vec{0,1,0}-ray*ray.y)*(inv*pixelStepY);
 double footprint=std::max(stellarNormalDifferential(ray,normal,dx,hitDistance).length(),stellarNormalDifferential(ray,normal,dy,hitDistance).length());
 return 1./std::max(1e-7,footprint);
}
inline double stellarFootprintWeight(double localRadius,double frequency){
 return smoothUnit((localRadius/frequency-1.6)/2.4);
}
inline constexpr double stellarMaxDetailFrequency=8192.;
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
// FastNoiseLite v1.1.1 (MIT): isotropic OpenSimplex2S and cellular distance
// for the compatibility renderer. Thread-local generators avoid allocation.
inline double surfaceNoise(Vec p,std::uint32_t seed){
 thread_local FastNoiseLite noise=[]{
  FastNoiseLite n;n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2S);n.SetFrequency(1.f);return n;
 }();
 noise.SetSeed(int(seed&0x7fffffffu));
 return std::clamp(.5+.5*double(noise.GetNoise(p.x,p.y,p.z)),0.,1.);
}
inline double stellarCellEdge(Vec p,std::uint32_t seed){
 thread_local FastNoiseLite cells=[]{
  FastNoiseLite n;n.SetNoiseType(FastNoiseLite::NoiseType_Cellular);n.SetFrequency(1.f);
  n.SetCellularDistanceFunction(FastNoiseLite::CellularDistanceFunction_Euclidean);
  n.SetCellularReturnType(FastNoiseLite::CellularReturnType_Distance2Sub);
  n.SetCellularJitter(.85f);return n;
 }();
 cells.SetSeed(int(seed&0x7fffffffu));
 return std::max(0.,1.+double(cells.GetNoise(p.x,p.y,p.z)));
}
// Modest display contrast; hot stars have less solar-style texture contrast.
inline double stellarGranulationContrast(double temperature){
 return std::lerp(.30,.13,smoothUnit((temperature-6500.)/11000.));
}
inline double stellarDisplayRadiance(double temperature){
 return std::clamp(1.7*std::pow(std::max(2500.,temperature)/5772.,.32),1.25,2.7);
}

// A bounded tangent displacement in the corotating frame. Neighboring
// granules expand/contract and shear locally rather than a whole map sliding.
inline Vec stellarConvection(Vec n,double time,double scale,double phase){
 double k=std::max(.75,scale);
 double a=std::sin(time*.61+phase),b=std::sin(time*.43+phase*1.7),c=std::sin(time*.79-phase);
 Vec v{std::sin(n.y*17.*k+phase)*a+ .45*std::sin(n.z*31.*k+phase)*b,
       std::sin(n.z*19.*k+phase)*b+ .45*std::sin(n.x*29.*k-phase)*c,
       std::sin(n.x*23.*k-phase)*c+ .45*std::sin(n.y*37.*k+phase)*a};
 return (n+(v-n*n.dot(v))*(.012/k)).unit();
}
// Slow coherent emergence and decay of magnetic contrast, not measured flux.
inline double stellarRegionCycle(double phase){
 return .55+.45*smoothUnit(.5+.5*std::sin(phase));
}
// Local packets travel in opposite directions from the two footpoints.
// All phases are continuous, including at a packet's periodic wrap.
inline double prominenceFlow(double u,double time,double phase){
 u=std::clamp(u,0.,1.);
 double a=.5+.5*std::cos(2*pi*(2.5*u-time*.72)+phase);
 double b=.5+.5*std::cos(2*pi*(2.*u+time*.49)-phase*.73);
 return .32+.50*std::pow(a,5.)+.18*std::pow(b,3.);
}
// Smooth, seeded magnetic-region geometry in stellar-radius units.
struct Prominence {Vec radial,tangent;double span,height,pulse;double sway{},twist{},phase{};};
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
  .6+.4*smoothUnit(.5+.5*std::sin(time*.63+phase)),
  .16*std::sin(time*.41+phase),.24*std::sin(time*.29+phase*1.3),phase};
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
inline Vec prominencePoint(const Prominence& loop,double t,double strand=0.){
 t=std::clamp(t,0.,1.);
 double a=pi*t,s=std::sin(a);
 double x=loop.span*std::cos(a);
 // Footpoints stay exactly on the sphere. The upper loop sways and twists;
 // individual strands spread into a braided ribbon near the apex.
 double bend=loop.span*loop.sway*s*s;
 double side=loop.span*s*(loop.twist*std::sin(2*a)+strand*.15*std::cos(2*a+loop.phase));
 Vec base=loop.radial*std::sqrt(std::max(0.,1.-x*x))+loop.tangent*x;
 Vec offset=loop.radial*(loop.height*s)+loop.tangent*bend+loop.radial.cross(loop.tangent)*side;
 return base+offset;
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
inline PhotosphereSample compatibilityPhotosphere(Vec normal,std::uint32_t seed,double time,double fine,double activity,double mu=1.,double micro=0.,double cellScale=1.,double resolvedPixels=0.){
 double angle=.035*time*(1.-.24*normal.y*normal.y),c=std::cos(angle),ss=std::sin(angle);
 Vec q{c*normal.x+ss*normal.z,normal.y,-ss*normal.x+c*normal.z};
 double phase=2*pi*double(seed%4093u)/4093.;
 Vec warped=stellarConvection(q,time,cellScale,phase);
 // Two convective cell scales share a smooth local flow. An independent
 // smaller warp causes cell boundaries to move at different rates.
 Vec a=warped*(18.*cellScale);
 Vec b=stellarConvection(warped,time*1.43,cellScale*2.7,phase+1.9)*(52.*cellScale);
 double coarse=smoothUnit(stellarCellEdge(a,seed)/.20);
 double small=fine>0.?smoothUnit(stellarCellEdge(b,seed^0x2479u)/.18):coarse;
 double lane=std::lerp(coarse,small,std::clamp(fine,0.,1.)*.65);
 double cell=surfaceNoise(warped*(21.*cellScale),seed);
 double region=surfaceNoise(q*6.,seed^0x37a2u);
 double life=stellarRegionCycle(time*.21+region*12.+phase);
 double spots=stellarSpotMask(region)*life*(.58+.42*surfaceNoise(warped*23.,seed^0x5219u));
 double facula=smoothUnit((region-.56)*8.)*(1.-smoothUnit((region-.76)*9.))*life;
 double convection=.085*std::sin(time*1.4+2*pi*cell+phase)*(.35+.65*lane);
 double sub=0.;
 if(micro>0.)sub=(surfaceNoise(stellarConvection(warped,time*1.8,cellScale*4.,phase+3.)*(95.*cellScale),seed^0x913du)-.5)*.24*std::clamp(micro,0.,1.);
 double act=std::clamp(activity,0.,2.);
 // In addition to large convective cells, resolved stars have independent
 // fine-scale structure; large giants must not lose all high frequencies.
 double fineScale=std::max(.75,cellScale);
 if(resolvedPixels>0.){
  // resolvedPixels is already derived from the ray footprint (including limb).
  constexpr double frequencies[]={84.,168.,336.,672.,1344.,2688.,5376.,8192.};
  constexpr double amplitudes[]={.34,.27,.23,.20,.18,.16,.14,.12};
  for(int k=0;k<8;++k){
   double frequency=frequencies[k]*fineScale;
   double weight=stellarFootprintWeight(resolvedPixels,frequency);
   if(weight<=0.)break;
   // Avoid multiplying a large seed offset by a high octave frequency.
   sub+=(surfaceNoise(warped*frequency+Vec{.27*std::sin(time*(.8+.17*k)+phase),double(k)*7.3,.27*std::cos(time*(.6+.11*k)-phase)},seed^std::uint32_t(0x3719u+97u*k))-.5)*weight*amplitudes[k];
  }
 }
 double heat=std::clamp(.73+.34*lane+.18*cell-.36*spots*act+.12*facula*stellarFaculaBoost(mu)*act+sub+convection,.17,1.55);
 return {lane,heat,spots,facula};
}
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
