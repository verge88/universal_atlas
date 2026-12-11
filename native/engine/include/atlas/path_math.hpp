#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <array>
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
// Reference interval through a spherical atmosphere in radius units.
struct PathAirInterval {double begin,end;};
inline std::optional<PathAirInterval> pathAirInterval(double b,double impact2,double thickness,double solidDistance){
 double h=(1.+thickness)*(1.+thickness)-impact2;
 if(thickness<=0.||h<=0.)return {};
 double lo=std::max(-b,-std::sqrt(h)),hi=std::min(std::sqrt(h),solidDistance-b);
 if(hi<=lo)return {};
 return PathAirInterval{lo,hi};
}
inline double pathAirVisibility(double radius,double mu,double solarAngle){
 radius=std::max(1.,radius);
 double horizon=-std::sqrt(std::max(0.,1.-1./(radius*radius)));
 double a=std::max(1e-5,solarAngle),x=std::clamp((mu-horizon+a)/(2*a),0.,1.);
 return x*x*(3.-2.*x);
}
// The planet cone sampler and the BSDF lobes form one mixture density.
struct OrbitalProposal {double diffuse,specular,planet;};
inline OrbitalProposal orbitalProposal(double fresnel,bool planets){
 double spec=std::clamp(fresnel,.08,.75),planet=planets?.65*(1.-spec):0.;
 return {1.-spec-planet,spec,planet};
}
inline double oceanWaveHeight(Vec p,double time,double spacing){
 auto keep=[&](double lo,double hi){double x=std::clamp((spacing-lo)/(hi-lo),0.,1.);return 1.-x*x*(3.-2.*x);};
 return .36*std::sin(p.dot({2,0,1})*pi/32-time*1.1)*keep(6,14)+.21*std::sin(p.dot({-1,1,3})*pi/32-time*1.7)*keep(4,9)+.09*std::sin(p.dot({5,2,-3})*pi/32-time*2.5)*keep(2,5);
}
// Same conservative angular bound used for eclipse candidate masks.
inline bool potentialEclipse(Vec delta,Vec sun,double solarDistance,double bodyRadius,double blockerRadius,double solarAngle){
 double along=delta.dot(sun);
 if(along<=-bodyRadius*3||along>=solarDistance+bodyRadius*3)return false;
 return (delta-sun*along).length()<=bodyRadius*3+blockerRadius+std::max(0.,along)*std::tan(solarAngle);
}
// A finite annular slab ray segment for ring geometry reference tests.
inline std::array<double,4> ringRayIntervals(Vec p,Vec d,Vec axis,double inner,double outer,double halfHeight,double limit){
 axis=axis.unit();d=d.unit();
 double z=p.dot(axis),k=d.dot(axis),lo=0.,hi=limit;
 if(std::abs(k)<1e-12){if(std::abs(z)>halfHeight)return {};}
 else {double a=(-halfHeight-z)/k,b=(halfHeight-z)/k;lo=std::max(lo,std::min(a,b));hi=std::min(hi,std::max(a,b));}
 if(hi<=lo)return {};
 Vec rp=p-axis*z,rd=d-axis*k;
 auto cylinder=[&](double radius)->std::optional<std::array<double,2>>{
  double dd=rd.dot(rd);
  if(dd<1e-20){if(rp.dot(rp)<=radius*radius)return std::array<double,2>{-1e30,1e30};return {};}
  double b=-rp.dot(rd)/dd;Vec closest=rp+rd*b;
  double h=(radius*radius-closest.dot(closest))/dd;
  if(h<0.)return {};
  return std::array<double,2>{b-std::sqrt(h),b+std::sqrt(h)};
 };
 auto outside=cylinder(outer);if(!outside)return {};
 lo=std::max(lo,(*outside)[0]);hi=std::min(hi,(*outside)[1]);if(hi<=lo)return {};
 if(auto hole=cylinder(inner)){
  double a=std::clamp((*hole)[0],lo,hi),b=std::clamp((*hole)[1],a,hi);
  if(b>a)return {lo,a,b,hi};
 }
 return {lo,hi,0.,0.};
}
// Reference camera-relative reprojection with the same bounded translation
// rule as the GPU. Result contains previous UV and previous ray distance.
inline std::optional<Vec> pathReproject(Vec ray,double depth,Vec delta,Vec f,Vec r,Vec u,double aspect){
 if(!(depth>0.&&aspect>0.)||delta.length()>depth*.25)return {};
 Vec point=ray.unit()*depth+delta;double z=point.dot(f),distance=point.length();
 if(z<=0.||distance<=0.)return {};
 Vec uv{.5+point.dot(r)/(z*1.154700538*aspect),.5+point.dot(u)/(z*1.154700538),distance};
 if(uv.x<=0.||uv.x>=1.||uv.y<=0.||uv.y>=1.)return {};
 return uv;
}
inline double mediumHg(double mu,double g){
 return (1-g*g)/(4*pi*std::pow(std::max(1e-5,1+g*g-2*g*std::clamp(mu,-1.,1.)),1.5));
}
inline double mediumHgCosine(double u,double g){
 double q=(1-g*g)/(1-g+2*g*u);
 return std::clamp((1+g*g-q*q)/(2*g),-1.,1.);
}
inline double mediumDistancePdf(double span,double cloudLength,bool inCloud){
 double chance=cloudLength>1e-8?.5:0.;
 return (1-chance)/span+(inCloud?chance/std::max(cloudLength,1e-8):0.);
}
// GPU-compatible two-float representation of a heliocentric position.
struct SplitPathPosition {std::array<float,3> high,low;};
inline SplitPathPosition splitPathPosition(Vec p){
 SplitPathPosition result{};
 std::array<double,3> values{p.x,p.y,p.z};
 for(int i=0;i<3;++i){result.high[i]=float(values[i]);result.low[i]=float(values[i]-double(result.high[i]));}
 return result;
}
inline Vec splitPathDelta(SplitPathPosition a,SplitPathPosition b){
 std::array<float,3> r{};
 for(int i=0;i<3;++i)r[i]=(a.high[i]-b.high[i])+(a.low[i]-b.low[i]);
 return {r[0],r[1],r[2]};
}
inline Vec averageSample(Vec previous,Vec sample,unsigned count){return previous+(sample-previous)/double(count+1);}
}
