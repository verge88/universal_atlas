#include "atlas/vegetation.hpp"
#include <iostream>
#include <set>
#include <unordered_map>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 constexpr double r=6371000.;Vec d=Vec{1,.05,1}.unit(),p=d*(r+10);
 auto forest=[](Vec){return ScatterSite{0,0,ExoRegion::forestlike};};
 auto a=scatterSurface(42,r,p,2,forest),b=scatterSurface(42,r,p,2,forest);
 check(a.instances.size()>100&&a.instances.size()<=3850&&a.instances.size()==b.instances.size(),"bounded dense forest");
 std::unordered_map<std::uint64_t,SurfaceInstance> ids;std::set<int> kinds;
 for(std::size_t i=0;i<a.instances.size();++i){auto& x=a.instances[i];check(x.id==b.instances[i].id&&x.position.x==b.instances[i].position.x&&x.height==b.instances[i].height,"deterministic instances");
  check(ids.emplace(x.id,x).second&&std::abs(x.position.length()-r)<.001&&x.height>0&&x.width>0,"unique grounded instances");kinds.insert(int(x.kind));}
 check(kinds.contains(int(ScatterKind::tree))&&kinds.contains(int(ScatterKind::grass)),"multiple vegetation layers");
 auto moved=scatterSurface(42,r,(d+Vec{0,1e-6,0}).unit()*(r+10),2,forest);int common=0;
 for(auto& x:moved.instances)if(auto it=ids.find(x.id);it!=ids.end()){++common;check((x.position-it->second.position).length()==0,"no swimming when camera moves");}
 check(common>100,"stable overlap across cube seam");
 auto low=scatterSurface(42,r,p,0,forest);check(low.instances.size()<=410,"quality cap");
 auto dryGrass=scatterSurface(42,r,p,2,[](Vec){return ScatterSite{0,0,ExoRegion::grasslike,0};});
 auto bankGrass=scatterSurface(42,r,p,2,[](Vec){return ScatterSite{0,0,ExoRegion::grasslike,1};});
 auto trees=[](const ScatterBatch& b){std::size_t n=0;for(auto& x:b.instances)if(x.kind==ScatterKind::tree)++n;return n;};
 check(trees(bankGrass)>trees(dryGrass),"riparian tree density");
 auto water=scatterSurface(42,r,p,2,[](Vec){return ScatterSite{-2,2,ExoRegion::lake};});check(water.instances.empty(),"no underwater objects");
 auto desert=scatterSurface(42,r,p,1,[](Vec){return ScatterSite{0,0,ExoRegion::dunes};});check(!desert.instances.empty(),"desert rocks");for(auto& x:desert.instances)check(x.kind==ScatterKind::rock,"no desert trees");
 ExoSurface gas;gas.biome=ExoBiome::gas;check(exoScatter(gas,p,2).instances.empty(),"no gas giant scatter");
 ScatterBatch fixture;fixture.anchor=p;
 SurfaceInstance rock;rock.id=123;rock.kind=ScatterKind::rock;rock.position=d*r;rock.height=8.;rock.width=5.;rock.color={.5,.4,.3};fixture.instances.push_back(rock);
 auto high=buildScatterGeometry(fixture,2),again=buildScatterGeometry(fixture,2),lowMesh=buildScatterGeometry(fixture,0);
 check(high.positions==again.positions&&high.normals==again.normals&&high.colors==again.colors,"deterministic rock geometry");
 check(high.positions.size()>lowMesh.positions.size()&&high.positions.size()==high.normals.size()&&high.positions.size()/3*4==high.colors.size()&&high.positions.size()/3*2==high.texcoords.size(),"geometry LOD and valid buffers");
 double lo=1e9,hi=-1e9;for(std::size_t j=0;j<high.positions.size();j+=3){Vec v{high.positions[j],high.positions[j+1],high.positions[j+2]};double z=(v+p-rock.position).dot(d);lo=std::min(lo,z);hi=std::max(hi,z);}
 check(lo<0&&hi>7.,"embedded volumetric rock");
 std::cout<<"Vegetation scatter tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
