#include "atlas/procedural.hpp"
#include "atlas/spatial.hpp"
#include <iostream>
#include <unordered_set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 Object g;g.id="Far galaxy";g.kind=Kind::galaxy;g.position={1e8,0,0};g.distancePc=1e8;g.extentPc=10000;
 std::vector<Object> base{g};SectorStream stream(base);
 Vec p=g.position+Vec{400,500,700};
 check(stream.update(p)&&stream.residentCount()==27,"sector neighbourhood");
 auto a=stream.population();check(a.counts.stars>0&&a.counts.planets>0&&a.counts.stars<=27*sectorStarLimit,"bounded population");
 check(!stream.update(p),"stationary camera no rebuild");
 std::unordered_set<std::string> ids;for(auto& o:a.objects)check(isProcedural(o)&&ids.insert(o.id).second,"unique model ID");
 for(auto& o:a.objects)if(o.kind==Kind::exoplanet)check(ids.contains(o.hostName),"planet host retained");
 check(stream.update(p+Vec{80,0,0},true,p)&&stream.residentCount()<=sectorResidentLimit,"pinned sector");
 check(stream.update({0,0,1e9})&&stream.residentCount()==0,"vacuum unload");
 check(stream.update(p),"reload sectors");auto b=stream.population();
 check(a.objects.size()==b.objects.size(),"stable sector population");
 for(std::size_t i=0;i<a.objects.size();++i)check(a.objects[i].id==b.objects[i].id&&(a.objects[i].position-b.objects[i].position).length()==0,"deterministic regeneration");
 base.insert(base.end(),b.objects.begin(),b.objects.end());SpatialIndex index(base,true,1,true);
 Camera cam;cam.position=p;cam.lookAt(p+Vec{1,0,0});auto s=index.select(cam,Mode::universe,false,1,1280,720,256);
 check(!s.indices.empty()&&s.indices.size()<=256,"far galaxy stream visible");
 for(auto id:s.indices)check(id>0&&id<base.size()&&base[id].kind==Kind::star,"tail index");
 check(stream.update(p,false)&&stream.residentCount()==0,"observed only");
 SectorStream unified(base,proceduralSeed,false);
 unified.update(p);check(unified.residentCount()==0&&unified.population().objects.empty(),"external galaxy owned by GS explorer");
 auto home=cartesian(266.4051,-28.936175,3000.);
 unified.update(home);check(unified.residentCount()>0,"legacy home sector retained");
 std::cout<<"Streaming sector tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
