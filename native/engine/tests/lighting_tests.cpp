#include "atlas/lighting.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 check(std::abs(stellarFlux(1,2)-.25)<1e-12,"inverse square");
 check(std::abs(lambertPhase(1)-1)<1e-12&&lambertPhase(-1)<1e-12&&std::abs(lambertPhase(0)-1/pi)<1e-12,"Lambert phase");
 check(visibleDisc(.01,.02,0)==0&&visibleDisc(.01,.02,.1)==1&&std::abs(visibleDisc(.02,.01,0)-.75)<1e-12,"disc eclipse");
 auto e=solarLighting(3,j2000,true,true),n=solarLighting(8,j2000,true,false);
 check(e.solar>.9&&e.solar<1.1&&n.solar<.002&&std::abs(e.solar*e.gain-1)<1e-12,"solar flux/exposure");
 auto moon=solarLighting(moonId,j2000,true,true),off=solarLighting(moonId,j2000,false,true);
 check(moon.extra[0].rgb.length()>0&&off.extra[0].rgb.length()==0,"planetshine");
 std::cout<<"Lighting tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
