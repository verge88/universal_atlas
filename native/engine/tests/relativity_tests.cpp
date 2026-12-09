#include "atlas/relativity.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
 auto s=blackHoleScales(1);check(std::abs(s.horizon-2.95325)<1e-10,"Schwarzschild radius");check(std::abs(s.isco/s.horizon-3)<1e-12,"ISCO");
 auto q=geodesicStep({1./3,0},.025);check(std::abs(q.u-1./3)<1e-14&&std::abs(q.v)<1e-14,"circular photon orbit");
 for(double r:{24.,32.,80.,100.}){
  double a=shadowAngle(r);check(std::abs(impactParameter(r,a)-criticalImpact)<1e-12,"critical angle");
  check(traceRay(r,a*.8).outcome==RayOutcome::captured,"capture");
  check(traceRay(r,a*1.2).outcome==RayOutcome::escaped,"escape");
  check(traceRay(r,pi).outcome==RayOutcome::escaped,"outward radial ray");
 }
 double r=1000,b=80,alpha=std::asin(b*std::sqrt(1-2/r)/r);
 auto coarse=traceRay(r,alpha,.02),fine=traceRay(r,alpha,.005);
 check(coarse.outcome==RayOutcome::escaped&&fine.outcome==RayOutcome::escaped,"weak-field escape");
 check(std::abs(coarse.phi-fine.phi)<.001,"step convergence");
 check(std::abs(fine.phi-(pi-std::asin(b/r)+4/b))<.005,"weak-field deflection");
 check(shadowAngle(80)<shadowAngle(24),"shadow angle decreases");
 bool invalid=false;try{blackHoleScales(0);}catch(const std::range_error&){invalid=true;}check(invalid,"mass validation");
 std::cout<<"Relativity tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
