#include "atlas/relativity.hpp"
#include <algorithm>
#include <stdexcept>
namespace ua {
BlackHoleScales blackHoleScales(double m){
 if(!std::isfinite(m)||m<=0)throw std::range_error("Invalid mass");
 double a=m*solarMassKm;return {2*a,3*a,6*a,criticalImpact*a};
}
double impactParameter(double r,double a){
 if(!std::isfinite(r)||r<=3||!std::isfinite(a)||a<0||a>pi)throw std::range_error("Invalid static observer");
 return r*std::sin(a)/std::sqrt(1-2/r);
}
double shadowAngle(double r){if(!std::isfinite(r)||r<=3)throw std::range_error("Observer outside photon sphere required");return std::asin(criticalImpact*std::sqrt(1-2/r)/r);}
Geodesic geodesicStep(Geodesic q,double h){
 auto a=[](double u){return 3*u*u-u;};
 double k1=q.v,l1=a(q.u),k2=q.v+h*l1/2,l2=a(q.u+h*k1/2),
 k3=q.v+h*l2/2,l3=a(q.u+h*k2/2),k4=q.v+h*l3,l4=a(q.u+h*k3);
 return {q.u+h*(k1+2*k2+2*k3+k4)/6,q.v+h*(l1+2*l2+2*l3+l4)/6};
}
RayTrace traceRay(double r,double angle,double step,int maxSteps){
 double b=impactParameter(r,angle);
 if(!(step>0)||step>.05||maxSteps<1)throw std::range_error("Invalid integration budget");
 if(b<1e-8)return {std::cos(angle)>0?RayOutcome::captured:RayOutcome::escaped,0};
 Geodesic q{1/r,std::cos(angle)/b};double phi=0;
 for(int i=0;i<maxSteps;++i){
  double h=std::min(step,.05*b);auto next=geodesicStep(q,h);
  if(next.u>=.5)return {RayOutcome::captured,phi+h*std::clamp((.5-q.u)/(next.u-q.u),0.,1.)};
  if(next.u<=0&&next.v<0)return {RayOutcome::escaped,phi+h*std::clamp(q.u/(q.u-next.u),0.,1.)};
  q=next;phi+=h;
 }
 return {RayOutcome::unresolved,phi};
}
double BlackHoleView::mass()const{switch(massPreset){case 0:return 10;case 2:return 6.5e9;default:return 4e6;}}
const char* BlackHoleView::name()const{switch(massPreset){case 0:return "Stellar mass (10 M_sun)";case 2:return "M87* mass example";default:return "Sgr A* mass example";}}
}
