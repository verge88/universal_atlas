#include "atlas/galaxy.hpp"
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
 std::cout<<"Galaxy population tests passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
