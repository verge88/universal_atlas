#include "atlas/exo_surface.hpp"
#include "atlas/surface_pages.hpp"
#include "atlas/terrain.hpp"
#include "atlas/height_tiles.hpp"
#include "atlas/body_visual.hpp"
#include "atlas/exoplanet.hpp"
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 Object p;p.id="Test b";p.kind=Kind::exoplanet;p.radiusKm=6371;p.hostRadiusKm=695700;p.temperatureK=5772;p.orbitAu=1;
 auto m=exoplanetSurface(p);check(m.solid()&&!m.radiusAssumed&&!m.temperatureAssumed&&m.temperatureK>240&&m.temperatureK<280,"physical inputs");
 auto same=exoplanetSurface(p);check(same.seed==m.seed,"stable seed");
 auto dem=exoElevation(m);check(bool(dem),"analytic terrain");
 double lo=1e9,hi=-1e9;
 for(int i=0;i<80;++i){auto d=cartesian(i*4.5,-70+i*1.75,1);double h=m.height(d);check(std::isfinite(h)&&std::abs(h)<=.006*m.radiusM&&dem->sample(d)==h&&same.height(d)==h,"deterministic bounded elevation");lo=std::min(lo,h);hi=std::max(hi,h);}
 check(hi-lo>100,"varied terrain");
 Tile t{0,0,-1,-1,2,1};auto mesh=buildPatch(t,m.radiusM,m.seed,12,m.ocean(),dem.get());auto tile=buildHeightTile(t,m.radiusM,m.seed,m.ocean(),dem.get());
 Vec d=cubeDirection(0,-1,-1);double bedAtCorner=m.height(d);Vec expected=d*(m.radiusM+bedAtCorner+m.waterDepth(d,bedAtCorner));
 check((mesh.origin+Vec{mesh.positions[0],mesh.positions[1],mesh.positions[2]}-expected).length()<2,"CPU terrain field");
 check((tile.origin+heightTilePosition(tile,0,0)-expected).length()<.1,"GPU tile terrain field");
 SurfaceCamera cam;cam.reset(m.radiusM,m.seed);cam.dem=dem;cam.ocean=m.ocean();cam.position=d*m.radiusM*.9;cam.clampGround();check(cam.altitude()>1.99,"collision follows procedural field");
 auto map=exoColorMap(m,32,16);check(map.size()==32*16*4&&map==exoColorMap(same,32,16),"deterministic shared color map");
 p.id="Test c";check(exoplanetSurface(p).seed!=m.seed,"different world");
 ExoSurface smallIce;smallIce.biome=ExoBiome::ice;smallIce.radiusM=500000;smallIce.temperatureK=47;check(!smallIce.hasAtmosphere(),"cold small moon has no artificial atmosphere shell");
 p.radiusKm=50000;auto gas=exoplanetSurface(p);check(!gas.solid()&&!exoElevation(gas)&&gas.height(d)==0,"no gas giant ground");
 std::set<ExoBiome> biomes;for(int j=0;j<240;++j){Object sample=p;sample.id="diverse "+std::to_string(j);sample.radiusKm=j%6==0?40000:6371;sample.orbitAu=.2+.025*j;biomes.insert(exoplanetSurface(sample).biome);}check(biomes.size()>=6,"planetary population diversity");
 p.radiusKm=0;p.orbitAu=0;auto unknown=exoplanetSurface(p);check(unknown.radiusAssumed&&unknown.temperatureAssumed,"explicit model assumptions");
 // Local metres preserve landing precision even when the atlas is far away.
 SurfaceCamera landing;landing.reset(m.radiusM,m.seed);landing.dem=dem;landing.ocean=m.ocean();
 const double r=m.radiusM/metresPerPc;Vec center{12000,-100,200},from{3*r,0,0},to{.9*r,0,0};
 auto entry=exoEntryFraction(from,to,m.radiusM);check(entry&&*entry>0&&*entry<1,"swept atmospheric entry");
 Vec relative=from+(to-from)*(*entry);enterExoFrame(landing,relative,{-1,.1,.2});
 check(std::abs(landing.position.length()/m.radiusM-terrainEnterRatio)<1e-10,"entry radius preserved");
 auto local=leaveExoLocalFrame(landing,true);
 check(std::abs(local.position.length()/r-terrainExitRatio)<1e-10,"exact local exit hysteresis");
 Vec orbitalOffset{.000002,-.000003,.000001};
 auto hostView=exoHostCamera(local,orbitalOffset),orbit=exoAtlasCamera(local,center,orbitalOffset);
 check(((hostView.position-orbitalOffset)-local.position).length()*metresPerPc<.001,"host-relative orbit projection is submillimetre");
 check((orbit.position-(center+hostView.position)).length()==0,"atlas position is explicitly approximate");
 check(orbit.forward().dot(landing.forward())>.9999,"exit view preserved");
 check(orbit.up().dot(landing.viewUp())>.9999,"exit camera roll preserved");
 Camera tilted;tilted.yaw=.7;tilted.pitch=.24;tilted.roll=.8;
 SurfaceCamera overlap;overlap.reset(m.radiusM,m.seed);overlap.dem=dem;
 enterExoFrame(overlap,Vec{.7,.4,.6}.unit()*2.2*r,tilted.forward(),tilted.up());
 check(overlap.forward().dot(tilted.forward())>.99999&&overlap.viewUp().dot(tilted.up())>.99999,"overlap view orientation");
 check(exoTerrainBlend(exoBlendOuter)==0&&exoTerrainBlend(exoBlendInner)==1&&exoTerrainBlend(terrainEnterRatio)==1&&exoTerrainBlend(terrainExitRatio)==1,"no render discontinuity at flight mode thresholds");
 double last=0;for(int i=0;i<=100;++i){double a=exoTerrainBlend(3.2-1.45*i/100.);check(a>=last&&a<=1,"monotone transition");last=a;}
 check(exoTerrainBlend(2.475)>.49&&exoTerrainBlend(2.475)<.51,"transition midpoint");
 // Re-enter from the same authoritative local frame, never subtract large atlas positions.
 auto cross=exoEntryFraction(local.position,local.position*.5,m.radiusM);
 check(cross&&*cross>0&&*cross<1,"local exit and entry round trip");
 Camera moving=local;moving.lookAt({});moving.speed=1./metresPerPc;moving.move(1,0,0,.1,false);
 check((moving.position-local.position).length()*metresPerPc>.05,"submetre motion at a distant host");
 check(!exoEntryFraction({1.1*r,0,0},{1.5*r,0,0},m.radiusM),"outward crossing cannot re-enter");
 check(!exoEntryFraction({1.1*r,0,0},{1.1*r,0,0},m.radiusM),"stationary camera cannot trigger entry");
 landing.position=landing.radial()*(landing.groundRadius()+2.);landing.clampGround();check(std::abs(landing.altitude()-2)<1e-6,"local metre precision");
 ExoSurface wet=m;wet.biome=ExoBiome::temperate;
 auto weather=wet.weather();check(weather.top>weather.base&&weather.coverage>0&&weather.coverage<1,"cloud shell");
 check(exoWeatherClock(2451546.)>exoWeatherClock(2451545.),"weather time");
 std::set<int> regions;
 for(int i=0;i<720;++i){auto d=cartesian(i*137.5-360*std::floor(i*137.5/360),-89+i*178./719,1);regions.insert(int(wet.region(d)));}
 check(regions.size()>=4,"regional diversity");
 auto drainage=wet.hydrology();check(drainage&&drainage==wet.hydrology(),"cached immutable drainage grid");
 bool river=false,lake=false;
 for(int i=0;i<int(drainage->cells().size());++i){auto& cell=drainage->cells()[i];auto d=drainage->direction(i);
  if(cell.downstream>=0&&cell.bed>0&&cell.runoff>=6.&&cell.spill-cell.bed<=1e-6&&wet.channel(d)>.9)river=true;
  double bed=wet.height(d),depth=wet.waterDepth(d,bed);
  if(bed>0&&cell.spill>cell.bed&&depth>0)lake=true;
  if(river&&lake)break;
 }
 check(river&&lake,"routed river and elevated lake");
 check(!gas.hydrology()&&gas.waterDepth({1,0,0},-100)==0,"gas has no hydrology");
 check(exoFaceResolution(0)==8192&&exoFaceResolution(1)==32768&&exoFaceResolution(2)==65536,"8K 32K and 64K virtual face resolution");
 // Planet morphologies are deterministic, distinct across seeds, and finite
 // on every cube face, including poles and without a physical gas surface.
 for(auto biome:{ExoBiome::airless,ExoBiome::desert,ExoBiome::ice,ExoBiome::volcanic,ExoBiome::gas}){
  ExoSurface a;a.seed=741923;a.biome=biome;
  ExoSurface b=a;b.seed+=17;
  double changed=0.,minH=1e20,maxH=-1e20;
  for(int face=0;face<6;++face)for(int j=0;j<=4;++j)for(int k=0;k<=4;++k){
   Vec p=cubeDirection(face,-1.+.5*j,-1.+.5*k);
   double h=a.height(p);auto c=a.color(p);
   check(std::isfinite(h)&&std::abs(h)<=.006*a.radiusM,"bounded diverse morphology");
   check(c.x>=0&&c.x<=1&&c.y>=0&&c.y<=1&&c.z>=0&&c.z<=1,"finite procedural color");
   check(h==a.height(p)&&(c-a.color(p)).length()==0,"deterministic morphology");
   changed+=(c-b.color(p)).length()+std::abs(h-b.height(p))/a.radiusM;
   minH=std::min(minH,h);maxH=std::max(maxH,h);
  }
  check(changed>.05,"seed-dependent appearance");
  check(a.solid()?maxH-minH>10.:maxH==0&&minH==0,"solid relief or gas shell");
 }
 // Cooling moves the regional snow line toward the equator without
 // changing the seed, coastline or the underlying elevation field.
 ExoSurface cold=wet,hot=wet;cold.temperatureK=225;hot.temperatureK=335;
 int coldSnow=0,hotSnow=0;
 for(int i=0;i<180;++i){
  auto p=cartesian(i*137.5-360*std::floor(i*137.5/360),-85+i*170./179,1);
  check(cold.height(p)==hot.height(p),"climate keeps geology stable");
  coldSnow+=cold.region(p)==ExoRegion::snow;hotSnow+=hot.region(p)==ExoRegion::snow;
 }
 check(coldSnow>hotSnow,"temperature-dependent snow line");
 ExoSurface detail;detail.seed=123;detail.biome=ExoBiome::airless;
 Tile root{0,0,-1,-1,2,1};for(int i=0;i<8;++i)root=tileChildren(root)[0];
 auto children=tileChildren(root);auto p0=exoColorPage(detail,children[0]),p1=exoColorPage(detail,children[1]);
 std::ostringstream ppm;writeExoColorMap(detail,32,ppm);auto raw=ppm.str();auto rgba=exoColorMap(detail,32,16);std::string prefix="P6\n32 16\n255\n";
 check(raw.starts_with(prefix)&&raw.size()==prefix.size()+32*16*3,"streamed full-map dimensions");
 for(std::size_t i=0;i<32*16;++i)for(int k=0;k<3;++k)check(static_cast<unsigned char>(raw[prefix.size()+3*i+k])==rgba[4*i+k],"export and map identical");
 check(p0.size()==colorPageBytes&&p0==exoColorPage(detail,children[0]),"deterministic high resolution page");
 for(int y=0;y<colorSide;++y)for(int k=0;k<4;++k){
  check(p0[(y*colorSide+colorSide-1)*4+k]==p1[(y*colorSide+1)*4+k],"shared right gutter");
  check(p0[(y*colorSide+colorSide-2)*4+k]==p1[(y*colorSide)*4+k],"shared left gutter");
 }
 auto m0=exoMaterialPage(detail,children[0]),m1=exoMaterialPage(detail,children[1]);
 check(m0.size()==colorPageBytes&&m0==exoMaterialPage(detail,children[0]),"deterministic 64K material");
 for(int y=0;y<colorSide;++y)for(int k=0;k<4;++k)check(m0[(y*colorSide+colorSide-1)*4+k]==m1[(y*colorSide+1)*4+k],"material shared gutter");
 auto mat=exoMaterial(detail,{1,.3,.2},1./65536.);
 check(mat.roughness>=.12&&mat.roughness<=.98&&std::abs(mat.gradient.dot(Vec{1,.3,.2}.unit()))<1e-10,"bounded tangent normal gradient");
 std::cout<<"Exoplanet procedural surface tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
