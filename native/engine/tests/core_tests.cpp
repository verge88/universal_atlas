#include "atlas/core.hpp"
#include "atlas/solar.hpp"
#include "atlas/exoplanet.hpp"
#include <stdexcept>
#include <iostream>
#include <fstream>
#include <filesystem>
using namespace ua;
static void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
int main(){
 try{
  check(std::abs(cartesian(90,0,10).z+10)<1e-10,"RA transform");
  Camera c;c.position={1e9,0,1e9};c.lookAt({1e9,0,1e9+10});auto p=c.project({1e9,0,1e9+1},800,600);
  check(p&&std::abs(p->x-400)<1e-9&&std::abs(p->depth-1)<1e-9,"camera relative projection");
  check(!c.project({1e9,0,1e9-1},800,600),"behind-camera culling");
  c.speed=10;c.move(1,1,0,.1,false);check(std::abs((c.position-Vec{1e9,0,1e9}).length()-1)<1e-6,"diagonal flight");
  for(double e:{0.,.2,.9}){double E=kepler(1,e);check(std::abs(E-e*std::sin(E)-1)<1e-12,"Kepler residual");}
  auto earth=planetPosition(planets[2],j2000);check(std::abs(earth.x+.17717125)<1e-6&&std::abs(earth.z+.96721448)<1e-6,"Earth J2000");
  for(auto& planet:planets){auto r=planetPosition(planet,j2000).length();check(r>0&&r<40,"orbital distance");}
  Vec d=Vec{1,2,3}.unit();check(terrainHeight(d,42)==terrainHeight(d,42)&&std::abs(terrainHeight(d,42))<=.006,"terrain bounds");
  check(std::abs(terrainPoint(d,42).length()-1-terrainHeight(d,42))<1e-12,"terrain radial displacement");
  auto path=std::filesystem::temp_directory_path()/"ua-core-test.tsv";
  {std::ofstream f(path);f<<"UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n"<<"id\tTest\tstar\t90\t0\t5\tFixture\t\n";}
  auto data=loadCatalog(path);check(data.size()==1&&data[0].id=="id"&&visible(data[0],Mode::local)&&!visible(data[0],Mode::cosmic),"catalog");
  {std::ofstream f(path,std::ios::app);f<<"quasar\tQ\tquasar\t0\t0\t9000000000\tFixture\t\n"<<"cluster\tCluster\tgalaxy_cluster\t0\t0\t100000000\tFixture\tExtentPc=500000;\n";}
  {std::ofstream f(path,std::ios::app);f<<"planet\tPlanet\tplanet\t0\t0\t10\tNASA\tHost: Star; OrbitAu=2; PeriodDays=300; Ecc=0.5; InclDeg=90; PlanetRadiusKm=6371;\n";}
  data=loadCatalog(path);check(data.size()==4&&visible(data[1],Mode::cosmic)&&data[2].extentPc==500000,"new catalog types and extent");
  const auto& exo=data[3];check(exo.hostName=="Star"&&exo.radiusKm==6371&&exo.orbitAu==2,"exoplanet metadata");
  check(std::abs(exoplanetOrbitOffset(exo,0).length()*pcAu-1)<1e-10,"exoplanet periastron");
  check(std::abs(exoplanetOrbitOffset(exo,pi).length()*pcAu-3)<1e-10,"exoplanet apastron");
  check((exoplanetPosition(exo,j2000)-exoplanetPosition(exo,j2000+300)).length()<1e-12,"exoplanet period");
  {std::ofstream f(path,std::ios::app);f<<"bad\tTest\tstar\t0\t91\t5\tFixture\t\n";}
  bool rejected=false;try{loadCatalog(path);}catch(...){rejected=true;}std::filesystem::remove(path);check(rejected,"reject invalid catalog");
  std::cout<<"Native core tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
