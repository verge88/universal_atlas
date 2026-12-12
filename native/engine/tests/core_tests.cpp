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
  Object moving;moving.kind=Kind::star;moving.ra=0;moving.dec=0;moving.distancePc=10;
  moving.position=cartesian(moving.ra,moving.dec,moving.distancePc);moving.astrometryEpochYear=2017.5;
  moving.pmraMasYr=1000;moving.pmdecMasYr=0;moving.hasProperMotion=true;
  auto propagated=propagateAstrometry(moving,2018.5);
  check(propagated.position.z<0&&std::abs(propagated.position.z+4.848136811e-5)<1e-9,"Gaia proper-motion propagation");
  moving.pmraMasYr=0;moving.pmdecMasYr=1000;auto northward=propagateAstrometry(moving,2018.5);
  check(northward.position.y>0&&std::abs(northward.position.y-4.848136811e-5)<1e-9,"Gaia declination proper motion");
  moving.hasProperMotion=false;moving.hasRadialVelocity=true;moving.radialVelocityKmS=1;
  auto radial=propagateAstrometry(moving,2018.5);
  check(std::abs(radial.distancePc-10.0000010227)<1e-8,"Gaia radial-velocity propagation");
  Camera c;c.position={1e9,0,1e9};c.lookAt({1e9,0,1e9+10});auto p=c.project({1e9,0,1e9+1},800,600);
  check(p&&std::abs(p->x-400)<1e-9&&std::abs(p->depth-1)<1e-9,"camera relative projection");
  check(!c.project({1e9,0,1e9-1},800,600),"behind-camera culling");
  c.speed=10;c.move(1,1,0,.1,false);check(std::abs((c.position-Vec{1e9,0,1e9}).length()-1)<1e-6,"diagonal flight");
  for(double e:{0.,.2,.9}){double E=kepler(1,e);check(std::abs(E-e*std::sin(E)-1)<1e-12,"Kepler residual");}
  auto earth=planetPosition(planets[2],j2000);check(std::abs(earth.x+.17717125)<1e-6&&std::abs(earth.z+.96721448)<1e-6,"Earth J2000");
  for(auto& planet:planets){auto r=planetPosition(planet,j2000).length();check(r>0&&r<40,"orbital distance");}
  Vec d=Vec{1,2,3}.unit();check(terrainHeight(d,42)==terrainHeight(d,42)&&std::abs(terrainHeight(d,42))<=.006,"terrain bounds");
  check(std::abs(terrainPoint(d,42).length()-1-terrainHeight(d,42))<1e-12,"terrain radial displacement");
  Object lowZ,highZ;lowZ.kind=highZ.kind=Kind::galaxy;lowZ.hasRedshift=highZ.hasRedshift=true;lowZ.redshift=.02;highZ.redshift=2.0;
  auto lowColor=galaxyRedshiftColor(lowZ),highColor=galaxyRedshiftColor(highZ);
  check(highColor.x>lowColor.x&&highColor.y<lowColor.y&&highColor.z<lowColor.z,"galaxy redshift color gradient");
  auto path=std::filesystem::temp_directory_path()/"ua-core-test.tsv";
  {std::ofstream f(path);f<<"UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n"<<"id\tTest\tstar\t90\t0\t5\tFixture\tEpoch=2017.5; PMRA=1000; PMDEC=0; RV=1; Parallax=200; ParallaxErr=0.1;\n"<<"DESI DR1 42\tGalaxy\tgalaxy\t180\t20\t418450000\tDESI DR1\tz=0.1; zerr=0.0002;\n";}
  auto data=loadCatalog(path);check(data.size()==2&&data[0].id=="id"&&visible(data[0],Mode::local)&&!visible(data[0],Mode::cosmic),"catalog");
  check(data[0].hasProperMotion&&data[0].hasRadialVelocity&&data[0].astrometryEpochYear==2017.5&&data[0].parallaxMas==200,"parse Gaia astrometry metadata");
  check(data[1].kind==Kind::galaxy&&data[1].hasRedshift&&std::abs(data[1].redshift-.1)<1e-12&&std::abs(data[1].redshiftError-.0002)<1e-12,"parse DESI redshift metadata");
  {std::ofstream f(path,std::ios::app);f<<"quasar\tQ\tquasar\t0\t0\t9000000000\tFixture\t\n"<<"cluster\tCluster\tgalaxy_cluster\t0\t0\t100000000\tFixture\tExtentPc=500000;\n";}
  {std::ofstream f(path,std::ios::app);f<<"planet\tPlanet\tplanet\t0\t0\t10\tNASA\tHost: Star; OrbitAu=2; PeriodDays=300; Ecc=0.5; InclDeg=90; PlanetRadiusKm=6371;\n";}
  data=loadCatalog(path);
  check(data.size()==5,"combined catalog fixture record count");
  auto byId=[&](const std::string& id)->const Object&{
   for(const auto& item:data)if(item.id==id)return item;
   throw std::runtime_error("Missing fixture: "+id);
  };
  const auto& quasar=byId("quasar");const auto& cluster=byId("cluster");
  check(quasar.kind==Kind::quasar&&visible(quasar,Mode::cosmic),"quasar type and cosmic visibility");
  check(cluster.kind==Kind::galaxyCluster&&visible(cluster,Mode::cosmic)&&cluster.extentPc==500000,"galaxy cluster type and extent");
  check(byId("DESI DR1 42").hasRedshift,"redshift metadata survives combined fixture");
  const auto& exo=byId("planet");check(exo.kind==Kind::exoplanet,"exoplanet type");check(exo.hostName=="Star"&&exo.radiusKm==6371&&exo.orbitAu==2,"exoplanet metadata");
  check(std::abs(exoplanetOrbitOffset(exo,0).length()*pcAu-1)<1e-10,"exoplanet periastron");
  check(std::abs(exoplanetOrbitOffset(exo,pi).length()*pcAu-3)<1e-10,"exoplanet apastron");
  check((exoplanetPosition(exo,j2000)-exoplanetPosition(exo,j2000+300)).length()<1e-12,"exoplanet period");
  {std::ofstream f(path,std::ios::app);f<<"bad\tTest\tstar\t0\t91\t5\tFixture\t\n";}
  bool rejected=false;try{loadCatalog(path);}catch(...){rejected=true;}std::filesystem::remove(path);check(rejected,"reject invalid catalog");
  std::cout<<"Native core tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
