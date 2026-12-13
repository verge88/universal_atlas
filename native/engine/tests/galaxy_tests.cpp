#include "atlas/galaxy.hpp"
#include "atlas/exoplanet.hpp"
#include "atlas/stellar.hpp"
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
 std::cout<<"Galaxy population tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
