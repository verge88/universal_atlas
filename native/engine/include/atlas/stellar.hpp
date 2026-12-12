#pragma once
#include "atlas/core.hpp"
#include "atlas/body_visual.hpp"
#include <algorithm>
namespace ua {
inline constexpr double solarRadiusKm=695700,solarTemperature=5772,solarIrradiance=1361;
inline double bvTemperature(double bv){
 if(!std::isfinite(bv)||bv<-.5||bv>3)return 0.;
 bv=std::clamp(bv,-.35,2.0);
 return 4600*(1/(.92*bv+1.7)+1/(.92*bv+.62));
}
// Three visible spectral samples relative to a 6500 K reference.
// Approximate RGB display response, not calibrated CIE/spectral rendering.
inline Vec stellarColor(double t){
 if(!(t>0))return {1,1,1};
 t=std::clamp(t,2500.,30000.);
 auto channel=[&](double lambda){return std::expm1(1.438776877e7/(lambda*6500.))/std::expm1(1.438776877e7/(lambda*t));};
 Vec c{channel(610),channel(550),channel(460)};
 return c/std::max({c.x,c.y,c.z});
}
inline double stellarTemperature(const Object& o){
 if(o.id=="Sun")return solarTemperature;
 if(o.temperatureK>0)return o.temperatureK;
 if(o.colorIndex<90)return bvTemperature(o.colorIndex);
 return 0.; // Gaia BP-RP is not Johnson B-V.
}
inline Vec stellarTint(const Object& o){
 double t=stellarTemperature(o);
 if(t>0)return stellarColor(t);
 // A broad-band color proxy for visual appearance only, never for radius/luminosity.
 if(o.gaiaColor<90)return stellarColor(bvTemperature(std::clamp(.65*(o.gaiaColor-.1),-.35,2.)));
 return {1,1,1};
}
inline Vec stellarEmissionTint(const Object& o){
 Vec c=stellarTint(o);return c/std::max(1e-8,.2126*c.x+.7152*c.y+.0722*c.z);
}
inline double estimatedRadiusPc(const Object& o){
 if(o.id=="Sun")return solarRadiusKm/(auKm*pcAu);
 if(o.radiusKm>0)return o.radiusKm/(auKm*pcAu);
 double t=stellarTemperature(o);
 if(!(o.luminositySolar>0&&t>0))return 0.;
 return solarRadiusKm/(auKm*pcAu)*std::sqrt(o.luminositySolar)*std::pow(solarTemperature/t,2);
}
// Photographic focus keeps the apparent disc small; manual flight can resolve it.
inline double stellarFocusDistance(double radiusPc){return radiusPc>0?std::max(150.*radiusPc,1e-10):2.;}
inline constexpr double resolvedStarPixels=24.;
inline bool resolvedStellarVisible(const Camera& camera,Vec center,double radius,int w,int h){
 if(!(radius>0&&w>0&&h>0))return false;
 Vec d=center-camera.position;double z=d.dot(camera.forward());
 if(z<=1e-12||d.length()<=radius||radius*h/(2*std::tan(pi/6)*z)<resolvedStarPixels)return false;
 return bodyBounds({d.dot(camera.right()),d.dot(camera.up()),z},radius,w,h).has_value();
}
inline double absoluteDisplayMagnitude(const Object& o){
 if(o.absoluteMagnitude<90)return o.absoluteMagnitude;
 if(o.apparentMagnitude<90&&o.distancePc>0)return o.apparentMagnitude-5*std::log10(o.distancePc/10.);
 if(o.luminositySolar>0)return 4.83-2.5*std::log10(o.luminositySolar);
 if(o.id=="Sun")return 4.83;
 return 99.;
}
inline double apparentMagnitudeAt(double absolute,double pc){
 return absolute<90?absolute+5*std::log10(std::max(pc,1e-12)/10.):12.;
}
inline double visualFluxRatio(double deltaMagnitude){return std::pow(10.,-.4*deltaMagnitude);}
// Photographic glare uses the existing magnitude reference, not irradiance
// in watts. The display exposure and resolved-disc fade only affect optics.
inline double stellarGlareFluxAtOnePc(double absolute){
 if(!(absolute<90.)||!std::isfinite(absolute))return 0.;
 return std::min(1e100,160.*visualFluxRatio(absolute-10.));
}
inline double stellarGlareStrength(double exposedFlux,double projectedRadius,double scale){
 auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);};
 // Keep the inverse-square flux across the entire solar-system range.
 // The display response is compressed, but it does not saturate at 19200.
 const double reference=stellarGlareFluxAtOnePc(4.83)*pcAu*pcAu;
 double response=.24+.76*std::pow(std::clamp(exposedFlux/reference,0.,1e12),.25);
 return smooth((exposedFlux-1200.)/18000.)*std::min(1.5,response)*(1.-smooth((projectedRadius-18.*scale)/(62.*scale)));
}
inline double stellarExposedFlux(double onePcFlux,double distance2,double ev){
 if(!(distance2>0.)||!(onePcFlux>0.))return 0.;
 return std::clamp(onePcFlux/distance2*std::exp2(ev),0.,1e100);
}
// Fraction of the apparent source disc not covered by one nearer opaque body.
// A small-angle circle overlap is sufficient for photographic-scale sources.
inline double stellarDiscVisibility(double a,double b,double separation){
 if(!(a>0.&&b>0.)||separation>=a+b)return 1.;
 if(separation<=std::abs(a-b))return b>=a?0.:1.-(b/a)*(b/a);
 double d=separation;
 double x=std::clamp((d*d+a*a-b*b)/(2*d*a),-1.,1.),y=std::clamp((d*d+b*b-a*a)/(2*d*b),-1.,1.);
 double area=a*a*std::acos(x)+b*b*std::acos(y)-.5*std::sqrt(std::max(0.,(-d+a+b)*(d+a-b)*(d-a+b)*(d+a+b)));
 return std::clamp(1.-area/(pi*a*a),0.,1.);
}
inline double stellarGlareExtent(double strength,int height){
 return strength>0.?std::max(0,height)*std::clamp(.15+.65*strength,.15,.98):0.;
}
// Compact point PSF has its own display-energy budget. It must not carry
// the full astronomical flux into a small rectangular raster primitive.
inline double stellarPointEnergy(double exposedFlux){
 exposedFlux=std::max(0.,exposedFlux);
 return exposedFlux<=24.?exposedFlux:std::min(96.,24.+8.*std::log2(exposedFlux/24.));
}
inline double stellarPointWindow(double radiusFraction){
 double x=std::clamp((radiusFraction-.74)/.26,0.,1.);
 return 1.-x*x*(3.-2.*x);
}
inline double stellarIrradiance(double luminosity,double distancePc){
 return luminosity>0?solarIrradiance*luminosity/std::pow(std::max(1e-12,distancePc*pcAu),2):0.;
}
}
