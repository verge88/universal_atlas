#include "atlas/universe.hpp"
#include "atlas/solar.hpp"
#include "atlas/spatial.hpp"
#include <iostream>
#include <stdexcept>
#include <set>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 Vec a{1,2,-3};check((worldToEcliptic(eclipticToWorld(a))-a).length()<1e-12,"frame round trip");
 Vec equinox=eclipticToWorld({1,0,0});check(std::abs(equinox.x*pcAu-1)<1e-12,"equinox");
 Vec solstice=eclipticToWorld({0,0,-1});check(solstice.y>0&&solstice.z<0,"obliquity sign");
 check(std::abs(eclipticToWorld(planetPosition(planets[2],j2000)).length()*pcAu-planetPosition(planets[2],j2000).length())<1e-12,"AU scaling");
 Camera cam;cam.position={0,0,2e9};Flight f;Vec end{0,0,presetDistance(1)};f.start(cam,end,{},1/pcAu,2);
 double last=cam.position.length();for(int i=0;i<21;++i){f.advance(cam,.1);check(cam.position.length()<=last,"monotonic approach");last=cam.position.length();}
 check(!f.active&&(cam.position-end).length()<1e-12&&solarDetail(cam.position),"flight arrives in solar frame");
 check(!solarDetail({0,0,1}),"solar detail range");
 std::vector<Object> o(2);o[0].kind=Kind::star;o[0].id="star";o[0].position={0,0,10};o[0].distancePc=10;
 o[1].kind=Kind::galaxy;o[1].id="galaxy";o[1].position={0,0,1e6};o[1].distancePc=1e6;
 SpatialIndex index(o);cam.position={};cam.lookAt({0,0,1});auto s=index.select(cam,Mode::universe,false,0,1000,800,8192);
 check(std::set<std::size_t>(s.indices.begin(),s.indices.end())==std::set<std::size_t>{0,1},"shared stars and galaxies");
 std::cout<<"Universe frame tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
