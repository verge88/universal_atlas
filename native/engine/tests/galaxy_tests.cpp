#include "atlas/galaxy.hpp"
#include "atlas/exoplanet.hpp"
#include "atlas/stellar.hpp"
#include "atlas/planet_flight.hpp"
#include <stdexcept>
#include <iostream>
using namespace ua;
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 GalaxyPopulation g;auto p=galaxyProfile("Andromeda (M31)");g.reset(p,42);
 check(g.size()==1000000000000ULL,"64-bit population");
 auto last=g.star(g.size()-1),first=g.star(0);
 check(last.id!=first.id&&last.luminositySolar>0,"addressable stars");
 auto local=g.nearby({},512);check(local.size()==512,"bounded local query");
 for(auto& s:local){auto id=std::stoull(s.id.substr(s.id.rfind('-')+1));check((g.star(id).position-s.position).length()==0,"stable streamed identity");}
 auto near=g.nearby(local.front().position,1);check(near.front().id==local.front().id,"revisit star");
 auto before=g.star(12345678901ULL);g.reset(p,42);check((before.position-g.star(12345678901ULL).position).length()==0,"reproducible");
 g.reset(p,43);check((before.position-g.star(12345678901ULL).position).length()>1e-6,"seed varies geometry");
 g.reset(p,42,[](Vec v){return v.x>0?1.:0.;});check(g.size()==p.population,"photo preserves population");
 auto light=g.nearby({p.radiusPc*.5,0,0},32);check(light.size()==32&&light.front().position.x>0,"image weighted region");
 auto unknown=galaxyProfile("SDSS 123456");check(unknown.population>=10000000000ULL&&unknown.kind<DeepKind::cluster,"unknown morphology");
 bool rejected=false;try{g.star(g.size());}catch(const std::out_of_range&){rejected=true;}check(rejected,"invalid id");
 Object measured;measured.id="DESI test";measured.kind=Kind::galaxy;measured.extentPc=22000;measured.morphology=-4;
 auto measuredProfile=galaxyProfile(measured);check(measuredProfile.radiusPc==22000&&measuredProfile.kind==DeepKind::elliptical,"observed catalog metadata");
 Object far;far.id="DESI frame";far.kind=Kind::galaxy;far.position={3e9,-2e9,1e9};
 auto frame=galaxyFrame(far,22000);
 check(std::abs(frame.x.dot(frame.y))<1e-12&&std::abs(frame.y.dot(frame.z))<1e-12&&frame.x.cross(frame.y).dot(frame.z)>.999999,"orthonormal galaxy frame");
 Camera w;w.position=frame.worldPosition({.3,2.1,-.4});w.speed=1200;w.lookAt(far.position);w.alignUp({0,1,0});
 auto lc=frame.enter(w);auto back=frame.leave(lc);
 check((w.position-back.position).length()<1e-5,"world position roundtrip");
 check((w.forward()-back.forward()).length()<1e-7&&(w.up()-back.up()).length()<1e-7,"orientation roundtrip");
 check(std::abs(w.speed-back.speed)<1e-8,"speed roundtrip");
 check(enterGalaxyDistance(frame,w.position)&&!leaveGalaxyDistance(lc.position),"entry hysteresis");
 auto exited=galaxyExitCamera(frame,lc,true);
 check(!enterGalaxyDistance(frame,exited.position)&&leaveGalaxyDistance(frame.localPosition(exited.position)),"forced exit avoids reentry");
 auto manual=galaxyExitCamera(frame,lc,false);check((manual.position-w.position).length()<1e-5,"continuous exit position");
 auto primary=g.star(42);
 auto sys=galaxyStarSystem(primary),again=galaxyStarSystem(primary);
 check(sys.size()>1&&sys.size()==again.size()&&sys.front().id==primary.id,"reproducible system");
 check(sys.front().radiusKm>0&&sys.front().temperatureK>0,"physical host");
 double prev=0;int planets=0;
 for(std::size_t i=1;i<sys.size();++i){
  const auto& p=sys[i];check(p.id==again[i].id&&p.orbitAu==again[i].orbitAu&&p.hostName==primary.id,"stable body identity");
  check(p.orbitAu>0&&p.periodDays>0&&p.radiusKm>0,"positive orbit and size");
  check(std::isfinite(exoplanetOffsetAt(p,j2000).length()),"finite local orbit");
  if(!p.localBody){++planets;check(p.orbitAu>prev&&p.kind==Kind::exoplanet,"ordered primary planets");prev=p.orbitAu;}
 }
 check(planets>=1&&planets<=6,"bounded planet count");
 Object planet=sys[1];planet.rotationDays=1.25;planet.axialTiltDeg=23.;
 constexpr double metres=auKm*pcAu*1000.;
 Camera host;host.position=exoplanetOffsetAt(planet,j2000)+Vec{1e7,-2e7,3e7}/metres;host.speed=100./metres;host.lookAt(exoplanetOffsetAt(planet,j2000));
 auto body=galaxyPlanetEnter(host,planet,j2000);auto restored=galaxyPlanetLeave(body,planet,j2000);
 check((restored.position-host.position).length()*metres<.01,"planet frame roundtrip metres");
 check((restored.forward()-host.forward()).length()<1e-7&&(restored.up()-host.up()).length()<1e-7,"planet frame orientation");
 check(std::abs(body.speed-100.)<1e-9,"planet speed metres per second");
 auto moved=galaxyPlanetLeave(body,planet,j2000+2.);auto fixed=galaxyPlanetEnter(moved,planet,j2000+2.);
 check((fixed.position-body.position).length()<.01,"body-fixed time transport");
 double radius=6371000.;auto ground=[&](Vec){return radius+1200.;};
 auto landed=constrainPlanetFlight(Vec{radius*2,0,0},Vec{radius-100,0,0},radius,ground);
 check(landed.length()>=ground(landed.unit())+1.99,"terrain collision");
 auto final=radialFlightStep(ground({1,0,0})+2.1,ground({1,0,0})+2.,.1);
 check(std::abs(final-ground({1,0,0})-2.)<1e-6,"landing converges");
 check(galaxyLocalWeight(1.0)==1.&&galaxyLocalWeight(2.)==0.,"LOD endpoints");
 check(std::abs(galaxyLocalWeight(1.4)-.5)<1e-12,"LOD midpoint");
 double lastWeight=1.;
 for(int i=0;i<101;++i){double weight=galaxyLocalWeight(1.+i*.01);check(weight<=lastWeight+1e-12&&weight>=0.&&weight<=1.,"monotone LOD fade");lastWeight=weight;}
 GalaxyCatalogIndex catalogIndex;
 Object realA;realA.id="Catalog A";realA.name="Known star A";realA.kind=Kind::star;realA.source="Gaia";realA.position=frame.worldPosition({.01,0,0});
 Object realB=realA;realB.id="Catalog B";realB.name="Known star B";realB.position=realA.position+frame.x*3.;
 Object synthetic=realA;synthetic.id="Synthetic";synthetic.source="Procedural / synthetic";
 Object distant=realA;distant.id="Foreground";distant.position={};
 std::vector<Object> catalog{realA,realB,synthetic,distant};catalogIndex.reset(frame,catalog,catalog.size());
 Vec localA=frame.localDirection(realA.position-frame.center);
 check(catalogIndex.size()==2,"observed index excludes procedural and foreground objects");
 check(catalogIndex.occupied(localA)&&!catalogIndex.occupied(localA+Vec{0,10,0}),"catalog exclusion radius");
 auto closest=catalogIndex.nearby(localA,8,10.);check(closest.size()==2&&closest[0].index==0&&closest[1].index==1,"catalog nearest order");
 check(catalogIndex.nearby(localA,1,1.).size()==1,"catalog radius and budget");
 check(catalogIndex.find(catalog,"known star a")->index==0&&!catalogIndex.find(catalog,"Synthetic"),"catalog name preserves original identity");
 Object mw;mw.id="Milky Way";mw.position=cartesian(266.416817,-29.007825,8000.);
 auto home=galaxyFrame(mw,15330.);check(home.y.dot(cartesian(192.85948,27.12825,1.))>.999999,"Milky Way plane");
 auto address=parseGalaxyAddress("Andromeda (M31)::999999999999");
 check(address&&address->galaxy=="Andromeda (M31)"&&address->index==999999999999ULL,"qualified 64-bit address");
 check(formatGalaxyAddress(address->galaxy,address->index)=="Andromeda (M31)::999999999999","address roundtrip");
 check(!parseGalaxyAddress("::42")&&!parseGalaxyAddress("M31::-1")&&!parseGalaxyAddress("M31::42x")&&!parseGalaxyAddress("M31::18446744073709551616"),"invalid qualified addresses");
 GalaxyGateway gateway;
 Object closeA=far;closeA.extentPc=22000.;
 Object closeB=closeA;closeB.id="Adjacent galaxy";closeB.position=far.position+Vec{80000,0,0};
 std::vector<Object> entries{closeA,closeB,mw,realA};gateway.reset(entries,entries.size());
 check(gateway.nearest(closeA.position)==std::optional<std::size_t>(0),"external galaxy automatic arrival");
 check(gateway.nearest(closeB.position)==std::optional<std::size_t>(1),"nearest overlapping galaxy");
 check(!gateway.nearest(mw.position)&&!gateway.nearest(closeA.position+Vec{0,1e6,0}),"home and vacuum excluded");
 check(gateway.nearest(closeA.position+Vec{0,closeA.extentPc*2.7,0})==std::optional<std::size_t>(0),"arrival radius");
 const double entry=galaxySystemEntryPc;Vec hostPos{1234.,-5678.,9000.};
 auto crossing=galaxySystemEntry(hostPos+Vec{-10*entry,0,0},hostPos+Vec{10*entry,0,0},hostPos);
 check(crossing&&std::abs(*crossing-.45)<1e-8,"fast system sphere crossing");
 check(!galaxySystemEntry(hostPos+Vec{-10*entry,2*entry,0},hostPos+Vec{10*entry,2*entry,0},hostPos),"system near miss");
 check(galaxySystemEntry(hostPos,hostPos,hostPos)==std::optional<double>(0.),"already inside system");
 check(!galaxySystemEntry(hostPos+Vec{2*entry,0,0},hostPos+Vec{3*entry,0,0},hostPos),"moving away from host");
 std::cout<<"Galaxy population tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
