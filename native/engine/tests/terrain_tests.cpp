#include "atlas/terrain.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 for(double v:{-1.,-.5,0.,.5,1.})check((cubeDirection(0,-1,v)-cubeDirection(4,1,v)).length()<1e-12,"cube edge continuity");
 auto far=terrainTiles({0,0,30},96),near=terrainTiles({0,0,1.00001},96);
 check(far.size()==6&&near.size()>far.size()&&near.size()<=96,"LOD budget/refinement");
 std::set<std::uint64_t> ids;double area=0;for(auto t:near){ids.insert(t.id);area+=t.size*t.size;}
 check(ids.size()==near.size()&&std::abs(area-24)<1e-10,"disjoint full frontier");
 int sampled=0;ElevationGrid counted([&](Vec){++sampled;return 0.;});
 auto detailed=terrainTiles({1.0000004,0,0},360,.10,20,42,false,&counted,6371000.);
 check(detailed.size()<=360&&sampled<=480,"bounded terrain LOD elevation samples");
 SurfaceCamera view;view.reset(6371000,42);view.renderForward=Vec{0,1,0};view.renderUp=Vec{0,0,1};check(view.forward().y==1&&view.viewUp().z==1,"exact render basis");view.reset(6371000,42);check(!view.renderForward&&!view.renderUp,"clear render basis");
 for(auto a:ids)for(auto b:ids)if(a!=b){auto p=b;while(p>7){p>>=3;check(p!=a,"ancestor in frontier");}}
 auto mesh=buildPatch(far[0],6371000,42,12);
 check(mesh.positions.size()==3*(13*13+48)&&mesh.indices.size()==6*(12*12+48),"mesh topology");
 check(mesh.positions.size()==mesh.normals.size(),"normals");
 for(auto i:mesh.indices)check(i<mesh.positions.size()/3,"index range");
 Vec d=cubeDirection(0,-1,-1),p=terrainPoint(d,42)*6371000;
 Vec vertex=mesh.origin+Vec{mesh.positions[0],mesh.positions[1],mesh.positions[2]};
 check((vertex-p).length()<1,"patch local coordinates");
 SurfaceCamera c;c.reset(6371000,42);c.descending=true;
 for(int i=0;i<200;++i)c.update(.1);
 check(!c.descending&&std::abs(c.altitude()-2)<1e-6,"assisted landing");
 c.move(0,0,-1,.1,true);check(c.altitude()>=1.999999,"radial collision");
 c.move(0,0,1,.1,true);check(c.altitude()>2,"ascend");
 check(std::abs(c.forward().dot(c.viewUp()))<1e-12,"orthogonal camera");
 c.zoom(100);check(c.altitude()>=1.999999,"zoom collision");
 auto dem=std::make_shared<const ElevationGrid>(4,2,std::vector<std::int16_t>{100,200,300,400,100,200,300,400});
 check(std::abs(dem->sample({1,0,0})-250)<1e-9,"DEM longitude wrap");
 Vec east{std::cos(pi/4),0,-std::sin(pi/4)};
 check(std::abs(dem->sample(east)-100)<1e-9,"DEM east longitude");
 SurfaceCamera mapped;mapped.reset(100000,42);mapped.dem=dem;mapped.position=east*100000;mapped.clampGround();
 check(std::abs(mapped.altitude()-2)<1e-8&&std::abs(mapped.groundRadius()-100100)<1e-8,"DEM collision");
 auto mappedMesh=buildPatch(terrainTiles({0,0,30},6)[0],100000,42,12,false,dem.get());
 check(!mappedMesh.positions.empty(),"DEM mesh");
 ElevationGrid half(4,2,{100,200,300,400,100,200,300,400},.5);
 check(std::abs(half.sample({1,0,0})-125)<1e-9,"LOLA half-metre scale");
 auto region=std::make_shared<const RegionalElevation>(64,64,-1.,1.,-1.,1.,1000.,std::vector<std::int16_t>(4096,250));
 ElevationGrid merged(4,2,{100,100,100,100,100,100,100,100},1.,region);
 check(std::abs(merged.sample({1,0,0})-1025.)<1e-8,"regional measured height");
 check(std::abs(merged.sample({0,0,-1})-100.)<1e-8,"regional global fallback");
 Vec edge{std::cos(.99*pi/180.),0.,-std::sin(.99*pi/180.)};
 check(std::abs(merged.sample(edge)-100.)<1e-8,"regional edge feather");
 std::vector<std::int16_t> holes(4096,-32768);
 ElevationGrid missing(4,2,{100,100,100,100,100,100,100,100},1.,std::make_shared<const RegionalElevation>(64,64,-1.,1.,-1.,1.,1000.,holes));
 check(std::abs(missing.sample({1,0,0})-100.)<1e-8,"regional nodata fallback");
 // Validate the disk format as well as interpolation.
 auto file=std::filesystem::temp_directory_path()/"ua-regional-elevation-test.uad";
 {
  std::ofstream out(file,std::ios::binary);
  out<<"UAR1 32 32 -1 1 -1 1 1000\n";
  const char sample[]={char(250),char(0)};
  for(int i=0;i<32*32;++i)out.write(sample,2);
 }
 auto loaded=RegionalElevation::load(file);
 check(loaded&&loaded->sample({1,0,0})&&std::abs(loaded->sample({1,0,0})->first-1025.)<1e-8,"regional file endian and scale");
 {std::ofstream out(file,std::ios::binary|std::ios::app);out.put(0);}
 check(!RegionalElevation::load(file),"reject regional trailing bytes");
 std::filesystem::remove(file);
 // Multiple overlapping datasets, finest-first, with a tiny forced LRU.
 auto dir=std::filesystem::temp_directory_path()/"ua-regional-cache-test";
 std::filesystem::create_directories(dir);
 auto writeRegion=[&](const char* name,int n,double west,double east,double offset){
  std::ofstream out(dir/name,std::ios::binary);
  out<<"UAR1 "<<n<<" "<<n<<" "<<west<<" "<<east<<" -1 1 "<<offset<<"\n";
  const char sample[]={0,0};for(int i=0;i<n*n;++i)out.write(sample,2);
 };
 writeRegion("coarse.uad",32,-2,2,1000);
 writeRegion("fine.uad",64,-1,1,2000);
 writeRegion("other.uad",64,19,21,3000);
 {
  auto cache=std::make_shared<const RegionalElevationCache>(dir,std::filesystem::path{},8192);
  check(cache->size()==3&&cache->residentBytes()==0,"regional index is metadata only");
  ElevationGrid multi(4,2,{100,100,100,100,100,100,100,100},1.,{},cache);
  check(std::abs(multi.sample({1,0,0})-2000.)<1e-8,"highest native sampling wins");
  Vec other{std::cos(20*pi/180.),0.,-std::sin(20*pi/180.)};
  check(std::abs(multi.sample(other)-3000.)<1e-8&&cache->residentBytes()<=8192,"regional demand eviction");
  check(std::abs(multi.sample({1,0,0})-2000.)<1e-8,"evicted patch reload deterministic");
  check(std::abs(multi.sample({0,0,-1})-100.)<1e-8,"uncovered global fallback");
  // At the fine patch edge, the coarse patch is available before global.
  Vec border{std::cos(.90*pi/180.),0.,-std::sin(.90*pi/180.)};
  double height=multi.sample(border);
  check(height>900.&&height<1600.,"overlap feather into coarser data");
  (void)multi.sample({1,0,0});
  writeRegion("other.uad",128,19,21,3000);
  check(std::abs(multi.sample(other)-100.)<1e-8&&cache->residentBytes()<=8192,"changed file cannot exceed indexed budget");
 }
 std::filesystem::remove_all(dir);
 std::cout<<"Terrain tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
