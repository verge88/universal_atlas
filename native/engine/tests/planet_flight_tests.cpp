#include "atlas/planet_flight.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 constexpr double r=6371000.;auto ground=[](Vec d){return 6371000.+100.*d.y;};
 check(resolvedPlanet(128*r,r)&&!resolvedPlanet(129*r,r),"distant mesh threshold");
 auto p=constrainPlanetFlight({r+1000,0,0},{r-10,0,0},r,ground);check(std::abs(p.length()-r-2)<1e-6,"ground contact");
 auto q=constrainPlanetFlight({3*r,0,0},{-3*r,0,0},r,ground);check(q.x>r,"no tunneling");
 auto free=constrainPlanetFlight({3*r,0,0},{3*r,500,0},r,ground);check((free-Vec{3*r,500,0}).length()<1e-6,"free movement above atmosphere");
 double x=3*r;for(int j=0;j<1000&&x>r+2;++j)x=radialFlightStep(x,r+2,.05);check(x==r+2,"continuous landing");
 for(int j=0;j<1000&&x<3*r;++j)x=radialFlightStep(x,3*r,.05);check(x==3*r,"continuous ascent");
 check(planetFlightSpeed(2)<planetFlightSpeed(2000000),"altitude speed scaling");
 std::cout<<"Unified planet flight tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
