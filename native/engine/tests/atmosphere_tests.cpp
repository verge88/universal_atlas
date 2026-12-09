#include "atlas/atmosphere.hpp"
#include "atlas/terrain.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
 auto h=raySphere({0,0,3},{0,0,-1},1);check(h&&std::abs((*h)[0]-2)<1e-12&&std::abs((*h)[1]-4)<1e-12,"sphere intersections");
 check(!raySphere({0,0,3},{1,0,0},1),"miss");check(rayleighPhase(-1)==rayleighPhase(1),"Rayleigh symmetry");
 check(miePhase(1)>100*miePhase(-1),"forward aerosol scatter");
 check(std::abs(sunDirection(.7).length()-1)<1e-12,"sun normalization");
 check(atmospherePreset(1).rayleigh.length()==0&&!atmospherePreset(1).ocean,"airless Mercury");
 check(atmospherePreset(3).ocean&&atmospherePreset(3).rayleigh.z>atmospherePreset(3).rayleigh.x,"Earth preset");
 SurfaceCamera c;c.reset(6371000,42);c.ocean=true;
 Vec d{1,0,0};for(int i=0;i<100;++i){d=cubeDirection(i%6,-.9+1.8*(i%10)/9.,-.9+1.8*(i/10)/9.);if(terrainHeight(d,42)<0)break;}
 check(terrainHeight(d,42)<0,"ocean test sample");c.position=d*c.radiusM;c.clampGround();check(c.altitude()>=1.999999&&c.position.length()>=c.radiusM+1.999999,"sea level clearance");
 std::cout<<"Atmosphere tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
