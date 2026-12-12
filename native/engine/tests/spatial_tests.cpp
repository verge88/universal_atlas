#include "atlas/spatial.hpp"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){
 try{
  std::vector<Object> objects;
  auto add=[&](Vec p,Kind kind,const char* src){Object o;o.position=p;o.distancePc=p.length();o.kind=kind;o.source=src;o.id=std::to_string(objects.size());objects.push_back(o);};
  for(int i=0;i<1024;++i)add({(i%32-16)*.2,(i/32-16)*.2,12},Kind::star,"HYG");
  for(int i=0;i<512;++i)add({(i%32-16)*.2,(i/32-8)*.2,-12},Kind::star,"HYG");
  for(int i=0;i<20;++i)add({double(i)*.01,0,10},Kind::star,"ESA Gaia DR3");
  for(int i=0;i<20;++i)add({double(i)*.01,0,9.5},Kind::star,"ESA Gaia DR4");
  add({0,0,10},Kind::exoplanet,"NASA");add({0,0,1e6},Kind::galaxy,"SDSS");
  SpatialIndex idx(objects);Camera cam;cam.lookAt({0,0,1});
  auto full=idx.select(cam,Mode::local,false,1,1000,800,8192,0);
  std::set<std::size_t> unique(full.indices.begin(),full.indices.end());
  check(unique.size()==full.indices.size(),"no duplicate parent/child samples");
  check(idx.select(cam,Mode::local,false,1,1000,800,8192,0).indices==full.indices,"stationary frontier ordering");
  for(std::size_t i=0;i<1024;++i)check(unique.contains(i),"visible front star preserved at full refinement");
  check(full.culled>0,"frustum culls rear cells");
  auto limited=idx.select(cam,Mode::local,false,1,1000,800,256,0);
  check(limited.indices.size()<=256,"hard point budget");
  auto gaia=idx.select(cam,Mode::local,true,1,1000,800,8192,0);
  check(gaia.indices.size()==40,"Gaia DR3 and DR4 are a separate star layer");
  for(auto i:gaia.indices)check(isGaia(objects[i]),"no unmatched HYG in Gaia layer");
  auto planets=idx.select(cam,Mode::local,true,2,1000,800,8192,0);
  check(planets.indices.size()==1&&objects[planets.indices[0]].kind==Kind::exoplanet,"kind filter");
  for(auto mode:{Mode::local,Mode::galactic,Mode::universe})for(bool useGaia:{false,true}){
   auto sky=idx.select(cam,mode,useGaia,0,1000,800,8192,0);
   check(std::none_of(sky.indices.begin(),sky.indices.end(),[&](auto i){return objects[i].kind==Kind::exoplanet;}),"photographic sky excludes host annotations");
   auto hostLayer=idx.select(cam,mode,useGaia,2,1000,800,8192,0);
   check(hostLayer.indices.size()==1&&objects[hostLayer.indices[0]].kind==Kind::exoplanet,"explicit host layer retained");
  }
  check(inLayer(objects[objects.size()-2],Mode::universe,false,0),"searched host can still be selected in sky mode");
  auto cosmic=idx.select(cam,Mode::cosmic,false,0,1000,800,8192,0);
  check(cosmic.indices.size()==1&&objects[cosmic.indices[0]].kind==Kind::galaxy,"galaxy layer");
  check(idx.select(cam,Mode::local,false,0,1000,800,0).indices.empty(),"zero budget");
  for(Kind kind:{Kind::nebula,Kind::cluster,Kind::galaxyCluster,Kind::quasar,Kind::pulsar,Kind::blackHole})
   add({0,0,extragalactic(kind)?9e9:3000},kind,"Observed fixture");
  SpatialIndex deepIndex(objects);
  for(Kind kind:{Kind::nebula,Kind::cluster,Kind::galaxyCluster,Kind::quasar,Kind::pulsar,Kind::blackHole}){
   auto layer=deepIndex.select(cam,Mode::universe,false,int(kind)+1,1000,800,8192,0);
   check(layer.indices.size()==1&&objects[layer.indices[0]].kind==kind,"observed layer filter");
  }
  auto combined=deepIndex.select(cam,Mode::universe,false,0,1000,800,8192,0);
  for(std::size_t i=objects.size()-6;i<objects.size();++i)
   check(std::find(combined.indices.begin(),combined.indices.end(),i)!=combined.indices.end(),"observed layer in common atlas");
  std::cout<<"Spatial tests passed: "<<idx.nodeCount()<<" nodes\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
