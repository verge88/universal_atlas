#include "atlas/procedural.hpp"
#include "atlas/spatial.hpp"
#include <iostream>
#include <set>
#include <unordered_map>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 Object known;known.id="Known";known.kind=Kind::star;known.position={0,0,1200};known.distancePc=1200;
 Object galaxy;galaxy.id="Known galaxy";galaxy.kind=Kind::galaxy;galaxy.position={0,0,800000};galaxy.distancePc=800000;
 std::vector<Object> observed{known,galaxy};
 auto a=generateUniverse(observed),b=generateUniverse(observed);
 check(a.counts.total()==a.objects.size()&&a.counts.stars>1000&&a.counts.galaxies>1000&&a.counts.planets>100,"population contains several scales");
 check(a.objects.size()==b.objects.size()&&observed.size()==2,"reproducible size and unchanged input");
 std::set<std::string> ids;std::unordered_map<std::string,const Object*> stars;
 for(std::size_t i=0;i<a.objects.size();++i){
  const auto& o=a.objects[i];const auto& p=b.objects[i];
  check(o.id==p.id&&(o.position-p.position).length()==0,"deterministic ID and position");
  check(isProcedural(o)&&ids.insert(o.id).second&&std::isfinite(o.distancePc)&&o.distancePc>=100&&o.distancePc<1.42e10+50000,"provenance, ID and range");
  if(o.kind==Kind::star){check(o.radiusKm>0&&o.luminositySolar>0&&o.temperatureK>0,"physical stellar model");stars.emplace(o.id,&o);}
 }
 for(const auto& o:a.objects)if(o.kind==Kind::exoplanet){
  auto it=stars.find(o.hostName);check(it!=stars.end()&&(it->second->position-o.position).length()==0&&o.orbitAu>0&&o.periodDays>0&&o.radiusKm>0,"valid planetary host and orbit");
 }
 auto objects=observed;objects.insert(objects.end(),a.objects.begin(),a.objects.end());
 SpatialIndex real(objects),generated(objects,true);Camera cam;cam.lookAt({0,0,1});
 for(bool gaia:{false,true}){
  auto s=selectCombined(real,&generated,cam,Mode::universe,gaia,0,1280,720,4096);
  std::set<std::size_t> u(s.indices.begin(),s.indices.end());check(u.size()==s.indices.size()&&u.size()<=4096,"combined hard budget and uniqueness");
  bool synthetic=false;for(auto id:s.indices)synthetic|=isProcedural(objects[id]);check(synthetic,"synthetic sky visible independently of Gaia");
  auto off=selectCombined(real,nullptr,cam,Mode::universe,gaia,0,1280,720,4096);
  for(auto id:off.indices)check(!isProcedural(objects[id]),"observed-only view");
 }
 auto unified=generateUniverse(observed,proceduralSeed,false);
 check(unified.counts.galaxies==a.counts.galaxies&&unified.counts.planets==a.counts.planets,"galaxy and home planet catalogs retained");
 check(unified.counts.stars<a.counts.stars,"duplicate legacy external population removed");
 for(const auto& o:unified.objects)check(o.kind!=Kind::star||o.id.find("PG STAR Known galaxy /")!=0,"no independent external star samples");
 std::cout<<"Procedural population: "<<a.counts.stars<<" stars, "<<a.counts.galaxies<<" galaxies, "<<a.counts.planets<<" planets, "<<a.counts.nebulae<<" nebulae, "<<a.counts.clusters<<" clusters\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
