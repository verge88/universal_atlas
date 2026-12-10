#pragma once
#include "atlas/core.hpp"
#include <algorithm>
namespace ua {
// Numerically stable ray/sphere intersection in sphere-radius units.
// Direction is normalized; all calculations on the CPU reference are double.
inline std::optional<double> traceSphere(Vec origin,Vec direction,Vec center,double radius){
 if(!(radius>0)||direction.length()==0)return {};
 Vec d=direction.unit(),q=(center-origin)/radius;double b=q.dot(d);
 Vec perpendicular=q-d*b;double h=1-perpendicular.dot(perpendicular);
 if(h<0)return {};double root=std::sqrt(h),t=b-root;
 if(t<=1e-6)t=b+root;
 if(t<=1e-6)return {};return t*radius;
}
inline double sphereSolidAngle(double radius,double distance){
 if(!(radius>0)||distance<=radius)return 0.;
 double s=radius/distance,s2=s*s;return 2*pi*s2/(1+std::sqrt(std::max(0.,1-s2)));
}
// Double-precision reference for terrain tracer's dielectric microfacet lobe.
inline double terrainGgxD(double nh,double rough){
 double a=rough*rough,a2=a*a,k=nh*nh*(a2-1.)+1.;
 return a2/std::max(1e-8,pi*k*k);
}
inline double terrainGgxG1(double nv,double rough){
 double a=rough*rough;return 2.*nv/std::max(1e-6,nv+std::sqrt(a*a+(1.-a*a)*nv*nv));
}
inline double terrainFresnel(double vh,double f0){return f0+(1.-f0)*std::pow(1.-std::clamp(vh,0.,1.),5.);}
inline double terrainBrdf(Vec n,Vec v,Vec l,double base,double rough,double f0){
 double nv=std::max(0.,n.dot(v)),nl=std::max(0.,n.dot(l));if(nv<=0.||nl<=0.)return 0.;
 Vec h=(v+l).unit();double nh=std::max(0.,n.dot(h)),vh=std::max(0.,v.dot(h)),F=terrainFresnel(vh,f0);
 return base*(1.-F)/pi+F*terrainGgxD(nh,rough)*terrainGgxG1(nv,rough)*terrainGgxG1(nl,rough)/std::max(1e-6,4.*nv*nl);
}
inline Vec averageSample(Vec previous,Vec sample,unsigned count){return previous+(sample-previous)/double(count+1);}
}
