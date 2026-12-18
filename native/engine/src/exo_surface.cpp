#include "atlas/exo_surface.hpp"
#include "atlas/elevation.hpp"
#include "atlas/stellar.hpp"
#include "atlas/terrain.hpp"
#include "atlas/surface_pages.hpp"
#include "atlas/body_visual.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <mutex>
#include <list>
#include <ostream>
#include <future>
namespace ua {
namespace {
std::uint32_t hash(std::uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
double unit(std::uint32_t x){return double(hash(x))/4294967296.;}
double smooth(double t){t=std::clamp(t,0.,1.);return t*t*(3-2*t);}
double noise(Vec p,std::uint32_t seed){
 int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 double a=smooth(p.x-x),b=smooth(p.y-y),c=smooth(p.z-z),v=0;
 for(int i=0;i<2;++i)for(int j=0;j<2;++j)for(int k=0;k<2;++k){
  auto h=seed^std::uint32_t(x+i)*374761393u^std::uint32_t(y+j)*668265263u^std::uint32_t(z+k)*2246822519u;
  v+=(i?a:1-a)*(j?b:1-b)*(k?c:1-c)*(2*unit(h)-1);
 }return v;
}
double fbm(Vec p,std::uint32_t seed,int n=5){
 double s=0,a=1,w=0;for(int i=0;i<n;++i){s+=a*noise(p,seed+unsigned(i)*31337u);w+=a;p=p*2.03;a*=.5;}return s/w;
}
Vec blend(Vec a,Vec b,double t){t=std::clamp(t,0.,1.);return a*(1-t)+b*t;}
double broad(const ExoSurface& m,Vec d){
 Vec q=d*(1.55+3.4*unit(m.seed+2100));Vec warp{noise(q,m.seed+9),noise(q,m.seed+19),noise(q,m.seed+29)};
 return fbm(q+warp*(.35+1.1*unit(m.seed+2101)),m.seed,5);
}
// Sample in 3D so fault lines and impact rims cross cube faces and poles.
// Each world blends two geological processes at independent orientations.
double formation(unsigned kind,Vec d,Vec axis,double field,double warp,double scale){
 double x=d.dot(axis),q=x+.15*warp;
 switch(kind){
 case 0:{ // Concentric ejecta, depressed floor and central rebound
  double r=std::sqrt(std::max(0.,2.-2.*x))*scale*(1.+.09*warp);
  auto rim=[](double t){return std::max(0.,1.-t*t);};
  return -.94*(1.-smooth((r-.55)/.43))+.83*rim((r-1.)/.12)+
         .32*rim((r-1.42)/.10)+.55*rim(r/.23);
 }
 case 1:{ // Continental rift and uplifted shoulders
  double a=std::abs(q)*scale;
  return (.63*(1.-smooth(std::abs(a-.32)/.25))-1.15*(1.-smooth(a/.19)))*smooth(.77+field);
 }
 case 2:{ // Stepped plateaus with eroded scarps
  double v=field*scale+.32*warp;
  return (std::floor(v)+smooth((v-std::floor(v)-.39)/.22))/scale;
 }
 case 3:{ // Shield mountains cut by summit calderas
  double r=std::abs(field+.35*warp)*scale;
  return 1.12*(1.-smooth(r))-.79*(1.-smooth(r/.23))-.31;
 }
 case 4:{ // Compressed parallel fold belts
  double a=.5+.5*std::cos(q*scale*8.+field*3.);
  return (a*a-.35)*smooth(.65+.9*field);
 }
 default: // Broken crust separated by dark, narrow fissures
  return .25*field-.92*(1.-smooth(std::abs(field+.24*warp)*scale*2.));
 }
}
struct Geology {
 unsigned first,second;
 Vec a,b;
 double scale,blendWeight,amplitude,grain;
};
const Geology& geology(unsigned seed){
 // Reuse only immutable per-world parameters on each terrain worker.
 thread_local unsigned last=0;
 thread_local Geology g{};
 if(g.scale==0.||last!=seed){
  auto axis=[&](unsigned i){
   double y=2.*unit(seed+i)-1.,r=std::sqrt(1.-y*y),angle=2*pi*unit(seed+i+1);
   return Vec{r*std::cos(angle),y,r*std::sin(angle)};
  };
  unsigned k=hash(seed+4010)%6;
  g={k,(k+1+hash(seed+4011)%5)%6,axis(4012),axis(4014),1.45+3.1*unit(seed+4016),
     .15+.32*unit(seed+4017),.0011+.0018*unit(seed+4018),.24+1.4*unit(seed+4019)};
  last=seed;
 }
 return g;
}
double relief(const ExoSurface& m,Vec d){
 double c=broad(m,d),ridge=1-std::abs(fbm(d*(8.+16.*unit(m.seed+2102)),m.seed+77,4));
 double mountains=std::pow(ridge,4)*smooth((c+.12)*3);
 // Erosion proxy: soften high slopes into worn ridges and carve narrow valleys.
 double erosion=smooth((ridge-.53)*2.1)*(.35+.65*smooth((c+.25)*2));
 // Seed-dependent tectonic contrast and warped ridge chains, rather than one
 // uniform noise landscape for every rocky world.
 double tectonics=.65+1.1*unit(m.seed+2041);
 Vec warp{noise(d*5.,m.seed+901),noise(d*5.,m.seed+902),noise(d*5.,m.seed+903)};
 double folds=std::pow(1.-std::abs(fbm(d*26.+warp*2.4,m.seed+1301,5)),5.);
 double base=.0018*c+tectonics*.0015*mountains*(1.-.40*erosion)+.00032*fbm(d*90.,m.seed+317,5);
 base+=.00048*tectonics*folds*smooth((c+.22)*3.);

 switch(m.biome){
 case ExoBiome::ocean:base-=.00055;break;
 case ExoBiome::temperate:base-=.00024;break;
 case ExoBiome::ice:base=.55*base+.00055*fbm(d*35.,m.seed+217,4);break;
 case ExoBiome::volcanic:base=1.5*base+.0008*std::pow(std::max(0.,noise(d*10.,m.seed+417)),2);break;
 case ExoBiome::airless:{
  // Local spherical Voronoi-like impact depressions with raised rims.
  Vec p=d*(10.+21.*unit(m.seed+2103));int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));double crater=0;
  for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j)for(int k=-1;k<=1;++k){
   auto h=m.seed^std::uint32_t(x+i)*73856093u^std::uint32_t(y+j)*19349663u^std::uint32_t(z+k)*83492791u;
   if(unit(h)>.12+.46*unit(m.seed+2104))continue;
   Vec center{x+i+unit(h+1),y+j+unit(h+2),z+k+unit(h+3)};
   double t=(p-center).length()/(.22+.42*unit(h+4));
   if(t<1.35)crater+=-.0009*std::pow(std::max(0.,1-t*t),2)+.00028*std::exp(-std::pow((t-.97)*8,2));
  }
  base=.45*base+crater;break;
 }
 default:break;
 }
 const auto& g=geology(m.seed);
 double primary=formation(g.first,d,g.a,c,warp.x,g.scale);
 double secondary=formation(g.second,d,g.b,warp.z,warp.y,5.7-g.scale*.65);
 double structure=std::lerp(primary,secondary,g.blendWeight);
 // Preserve a sea-level reference for drainage and ocean coverage.
 double weight=m.ocean()?.70:.43;
 return base*weight+g.amplitude*structure+(m.ocean()?.00032*(unit(m.seed+4020)-.5):0.);
}
}
const char* exoBiomeName(ExoBiome b){
 switch(b){case ExoBiome::airless:return "Airless rocky";case ExoBiome::desert:return "Arid rocky";case ExoBiome::temperate:return "Temperate model";case ExoBiome::ocean:return "Ocean model";case ExoBiome::ice:return "Icy world";case ExoBiome::volcanic:return "Hot volcanic model";case ExoBiome::gas:return "Gas / ice giant";}return "Unknown";
}
int ExoSurface::atmosphereProfile()const{
 switch(biome){case ExoBiome::airless:return 15;case ExoBiome::desert:return 16;case ExoBiome::temperate:case ExoBiome::ocean:return 17;case ExoBiome::ice:return 18;case ExoBiome::volcanic:return 19;case ExoBiome::gas:return 20;}return 15;
}
ExoSurface exoplanetSurface(const Object& o){
 ExoSurface m;std::uint32_t s=2166136261u;for(unsigned char ch:o.id){s^=ch;s*=16777619u;}m.seed=hash(s);
 m.radiusAssumed=!(std::isfinite(o.radiusKm)&&o.radiusKm>0);
 m.radiusM=m.radiusAssumed?6371000.:o.radiusKm*1000.;
 double stellarOrbit=o.localBody&&o.localBody->role==LocalBodyRole::moon?o.localBody->parentAu:o.orbitAu;
 double stellarPeriod=o.localBody&&o.localBody->role==LocalBodyRole::moon?o.localBody->parentPeriod:o.periodDays;
 m.yearDays=stellarPeriod>0?stellarPeriod:stellarOrbit>0?365.25*std::pow(stellarOrbit,1.5):365.25;
 m.temperatureAssumed=!(o.temperatureK>0&&o.hostRadiusKm>0&&o.orbitAu>0);
 if(!m.temperatureAssumed){
  // Zero greenhouse, Bond albedo .3, uniform redistribution; not a measured climate.
  m.irradiance=std::pow(o.hostRadiusKm/solarRadiusKm,2)*std::pow(o.temperatureK/solarTemperature,4)/(stellarOrbit*stellarOrbit);
  m.temperatureK=std::clamp(278.3*std::pow(.7*m.irradiance,.25),20.,3000.);
 }else{
  m.temperatureK=130+480*unit(m.seed+11);m.irradiance=std::pow(m.temperatureK/278.3,4)/.7;
 }
 m.irradiance=std::clamp(m.irradiance,1e-8,1e8);
 double r=m.radiusM/6371000.,q=unit(m.seed+12);
 if(o.localBody&&o.localBody->role!=LocalBodyRole::companion)m.biome=m.temperatureK<150?ExoBiome::ice:ExoBiome::airless;
 else if(r>=2.5)m.biome=ExoBiome::gas;
 else if(m.temperatureK>750)m.biome=q<.72?ExoBiome::volcanic:ExoBiome::airless;
 else if(m.temperatureK<190)m.biome=q<.68?ExoBiome::ice:ExoBiome::airless;
 else if(r<.38)m.biome=ExoBiome::airless;
 else if(m.temperatureK>390)m.biome=q<.34?ExoBiome::volcanic:q<.55?ExoBiome::airless:ExoBiome::desert;
 else if(m.temperatureK<225)m.biome=q<.45?ExoBiome::ice:q<.72?ExoBiome::airless:ExoBiome::desert;
 else if(q<.12)m.biome=ExoBiome::airless;
 else if(q<.32)m.biome=ExoBiome::desert;
 else if(q<.72)m.biome=ExoBiome::temperate;
 else m.biome=ExoBiome::ocean;
 return m;
}
ExoWeather ExoSurface::weather()const{
 double s=double(seed%4096u)/37.;
 switch(biome){
 case ExoBiome::temperate:return {.007,.012,.49+.08*unit(seed+421),s};
 case ExoBiome::ocean:return {.007,.014,.42+.06*unit(seed+421),s};
 case ExoBiome::volcanic:return {.009,.017,.61,s};
 default:return {0,0,1,s};
 }
}
double exoWeatherClock(double jd){return (jd-2451545.)*.025;}
std::shared_ptr<const Hydrology> ExoSurface::hydrology()const{
 if(!hasDrainage())return {};
 // Radius-independent normalized grid; eight recently used immutable worlds.
 // Hot vertex sampling bypasses the mutex with a thread-local last lookup.
 using Key=std::pair<std::uint32_t,ExoBiome>;
 using Entry=std::pair<Key,std::shared_ptr<const Hydrology>>;
 static std::mutex lock;static std::list<Entry> cache;
 thread_local Entry last{};
 const Key key{seed,biome};if(last.second&&last.first==key)return last.second;
 std::lock_guard<std::mutex> guard(lock);
 auto it=std::find_if(cache.begin(),cache.end(),[&](const Entry& e){return e.first==key;});
 if(it==cache.end()){
  const bool liquid=ocean();
  auto grid=std::make_shared<const Hydrology>(192,96,liquid,[this](Vec d){return relief(*this,d);},[this,liquid](Vec d){
   const double wet=.5+.5*fbm(d*7.,seed+661,4);
   return (liquid?1.:.18)*(.2+1.6*wet)*(1.-.6*std::abs(d.y));
  });
  cache.emplace_front(key,std::move(grid));if(cache.size()>8)cache.pop_back();
 }else cache.splice(cache.begin(),cache,it);
 last=cache.front();return last.second;
}
double ExoSurface::waterDepth(Vec d,double bedM)const{
 if(!ocean())return 0.;
 auto grid=hydrology();auto s=grid->sample(d);
 double lake=s.lakeMask>.5?std::max(0.,s.lakeLevel*radiusM-bedM)*smooth((s.lakeMask-.5)*8.):0.;
 double river=s.river>.55?radiusM*s.riverDepth*.18*smooth((s.river-.55)/.45):0.;
 return std::max({0.,-bedM,lake,river});
}
double ExoSurface::channel(Vec d)const{auto grid=hydrology();return grid?grid->sample(d).river:0.;}
const char* exoRegionName(ExoRegion b){
 switch(b){case ExoRegion::bareRock:return "Bare rock";case ExoRegion::dunes:return "Dunes";case ExoRegion::grasslike:return "Grassland-like";case ExoRegion::forestlike:return "Forest-like";case ExoRegion::tundra:return "Tundra";case ExoRegion::snow:return "Snow";case ExoRegion::glacier:return "Glacier";case ExoRegion::basalt:return "Basalt";case ExoRegion::lava:return "Hot lava-like";case ExoRegion::river:return "River-like valley";case ExoRegion::canyon:return "Dry canyon";case ExoRegion::shallowWater:return "Shallow water";case ExoRegion::deepWater:return "Deep water";case ExoRegion::cloudBands:return "Cloud bands";case ExoRegion::lake:return "Inland lake";}return "Unknown";
}
namespace {
ExoRegion classify(const ExoSurface& model,Vec d,double h,const HydroSample& hyd){
 double lat=std::abs(d.y);auto biome=model.biome;auto seed=model.seed;
 double wet=.5+.5*fbm(d*7.,seed+661,4),detail=.5+.5*fbm(d*28.,seed+561,4);
 switch(biome){
 case ExoBiome::gas:return ExoRegion::cloudBands;
 case ExoBiome::airless:return ExoRegion::bareRock;
 case ExoBiome::desert:return hyd.river>.55?ExoRegion::canyon:detail>.47?ExoRegion::dunes:ExoRegion::bareRock;
 case ExoBiome::volcanic:return detail>.67&&h>.0004?ExoRegion::lava:ExoRegion::basalt;
 case ExoBiome::ice:return wet>.4?ExoRegion::glacier:ExoRegion::snow;
 case ExoBiome::temperate:case ExoBiome::ocean:
  if(h<0)return h<-.00045?ExoRegion::deepWater:ExoRegion::shallowWater;
  if(hyd.lakeMask>.5&&hyd.lakeLevel>h)return ExoRegion::lake;if(hyd.river>.55)return ExoRegion::river;
  if(lat+h*140>.86)return ExoRegion::snow;
  if(lat+h*140>.67)return ExoRegion::tundra;
  return wet>.57?ExoRegion::forestlike:wet>.30?ExoRegion::grasslike:ExoRegion::dunes;
 }return ExoRegion::bareRock;
}
double modelHeight(const ExoSurface& m,Vec d,const HydroSample& s,bool fine){
 if(!m.solid())return 0.;
 double h=relief(m,d)+s.bedDelta-s.river*s.riverDepth*(m.biome==ExoBiome::desert?1.8:1.);
 if(fine){
  h+=geology(m.seed).grain*(.000075*fbm(d*800.,m.seed+999,8)+.000006*fbm(d*30000.,m.seed+731,7));
  // Metre-scale detail is normalized by radius, not enlarged on giant planets.
  double f=std::clamp(m.radiusM/32.,100.,1e7);
  h+=(2.8*fbm(d*f,m.seed+9121,4)+.48*noise(d*std::min(f*8.,2e7),m.seed+9122))/m.radiusM;
 }
 return std::clamp(h,-.006,.006);
}
}
ExoRegion ExoSurface::region(Vec d)const{d=d.unit();auto grid=hydrology();HydroSample hyd=grid?grid->sample(d):HydroSample{};return classify(*this,d,modelHeight(*this,d,hyd,true),hyd);}
std::optional<double> exoEntryFraction(Vec from,Vec to,double radiusM){
 const double r=radiusM/metresPerPc*terrainEnterRatio;
 if(!(r>0))return {};
 // No immediate re-entry on outward motion (including after manual exit).
 if(from.length()<=r)return to.length()<from.length()-1e-18?std::optional<double>(1.):std::nullopt;
 return approachFraction(from,to,r);
}
double exoTerrainBlend(double ratio){return smooth((exoBlendOuter-ratio)/(exoBlendOuter-exoBlendInner));}
void enterExoFrame(SurfaceCamera& s,Vec relativePc,Vec forward,Vec up){
 s.position=relativePc*metresPerPc;
 if(s.position.length()<s.radiusM*.5)s.position=Vec{1,0,0}*s.radiusM;
 Vec f=forward.unit(),n=s.north(),e=n.cross(s.radial()).unit();
 s.pitch=std::clamp(std::asin(std::clamp(f.dot(s.radial()),-1.,1.)),-pi/2+.003,pi/2-.003);
 s.yaw=std::atan2(f.dot(e),f.dot(n));s.clampGround();s.alignUp(up);
}
Camera leaveExoLocalFrame(const SurfaceCamera& s,bool outside){
 Camera cam;Vec p=s.position;
 if(outside&&p.length()<s.radiusM*terrainExitRatio)p=s.radial()*(s.radiusM*terrainExitRatio);
 cam.position=p/metresPerPc;
 Vec f=s.forward();cam.yaw=std::atan2(f.x,f.z);cam.pitch=std::clamp(std::asin(std::clamp(f.y,-1.,1.)),-pi*.499,pi*.499);
 cam.alignUp(s.viewUp());cam.speed=std::max(1e-10,s.radiusM/metresPerPc*.1);return cam;
}
Camera exoHostCamera(const Camera& local,Vec orbit){Camera cam=local;cam.position=orbit+local.position;return cam;}
Camera exoAtlasCamera(const Camera& local,Vec host,Vec orbit){Camera cam=exoHostCamera(local,orbit);cam.position=host+cam.position;return cam;}
Camera leaveExoFrame(const SurfaceCamera& s,Vec center,bool outside){return exoAtlasCamera(leaveExoLocalFrame(s,outside),center,{});}
double ExoSurface::height(Vec d)const{
 if(!solid())return 0.;d=d.unit();auto grid=hydrology();
 return radiusM*modelHeight(*this,d,grid?grid->sample(d):HydroSample{},true);
}
Vec ExoSurface::color(Vec d)const{
 d=d.unit();double c=broad(*this,d),n=.5+.5*fbm(d*28.,seed+561,4);
 auto grid=hydrology();HydroSample hyd=grid?grid->sample(d):HydroSample{};
 double h=modelHeight(*this,d,hyd,false);auto region=classify(*this,d,h,hyd);
 // Use the very same bed as the terrain mesh. The broad relief remains
 // legible even when the image is viewed in grayscale from orbit.
 double elevation=smooth(.5+410.*h);
 switch(biome){
 case ExoBiome::gas:{
  double latitude=d.y*(18.+53.*unit(seed+2200));
  double band=.5+.5*std::sin(latitude+(1.+4.*unit(seed+2201))*fbm(d*5.,seed+3,4));
  // An oval vortex with a bright rim, sampled in a local tangent frame.
  double lon=2*pi*unit(seed+2202),y=1.3*unit(seed+2203)-.65;
  Vec east{-std::sin(lon),0,std::cos(lon)};
  Vec center=Vec{east.z,0,-east.x}*std::sqrt(1-y*y)+Vec{0,y,0};
  Vec delta=d-center;
  double oval=(delta-east*(delta.dot(east)*.55)).length()/(.05+.12*unit(seed+2204));
  band=std::lerp(.12+.78*smooth(oval),band,smooth((oval-.82)/.32));
  const Vec dark[]={{.31,.44,.62},{.52,.25,.13},{.16,.43,.48},{.33,.30,.45}};
  const Vec light[]={{.86,.75,.56},{.95,.77,.48},{.71,.89,.87},{.81,.72,.84}};
  auto style=hash(seed+183)%4;double t=.38*unit(seed+2205);
  return blend(blend(dark[style],dark[(style+1)%4],t),blend(light[style],light[(style+1)%4],t),.76*band+.24*n);
 }
 case ExoBiome::airless:{
  const Vec dark[]={{.13,.14,.16},{.22,.13,.095},{.23,.22,.21},{.17,.23,.21}};
  const Vec light[]={{.52,.55,.61},{.68,.44,.28},{.72,.70,.65},{.56,.64,.53}};
  unsigned style=hash(seed+183)%4;double province=smooth((c+.32)*1.8);
  return blend(dark[style],light[style],.23*province+.15*n+.62*elevation);
 }
 case ExoBiome::desert:{
  const Vec dark[]={{.28,.15,.085},{.20,.20,.23},{.29,.21,.15},{.24,.12,.10}};
  const Vec light[]={{.79,.57,.32},{.72,.71,.64},{.75,.71,.55},{.65,.34,.23}};
  unsigned style=hash(seed+183)%4;double province=smooth((c+.28)*2.);
  double strata=.5+.5*std::sin(h*(13000.+26000.*unit(seed+2207))+4.*fbm(d*12.,seed+733,4));
  return blend(blend(dark[style],light[style],.22*province+.12*n+.14*strata+.52*elevation),dark[style]*.72,hyd.river*.55);
 }
 case ExoBiome::volcanic:return region==ExoRegion::lava?blend({.24,.035,.01},{.8,.24,.055},n):blend({.10,.075,.07},{.34,.19,.12},.64*elevation+.36*n);
 case ExoBiome::ice:{
  Vec dark=unit(seed+11)<.5?Vec{.25,.36,.46}:Vec{.30,.29,.27};
  double fissure=1.-smooth(std::abs(fbm(d*(22.+47.*unit(seed+2206)),seed+129,5))/.10);
  return blend(blend(dark,{.87,.91,.94},smooth(.29*n+.22*std::abs(d.y)+.58*elevation+.19*c)),dark,.46*fissure);
 }
 case ExoBiome::temperate:case ExoBiome::ocean:{
  if(h<0){
   double mineral=unit(seed+2208);
   return blend({.025,.07+.11*mineral,.24},{.06+.10*mineral,.24+.24*mineral,.44},smooth(1+h*1350));
  }
  auto r=region;
  if(r==ExoRegion::lake)return blend({.035,.13,.26},{.09,.32,.40},smooth(1-std::max(0.,hyd.lakeLevel-h)/.00045));
  Vec land=r==ExoRegion::forestlike?blend({.11,.25,.13},{.26,.42,.18},n):
           r==ExoRegion::grasslike?blend({.27,.39,.17},{.48,.49,.25},n):
           r==ExoRegion::river?Vec{.12,.29,.34}:
           r==ExoRegion::tundra?blend({.32,.32,.27},{.56,.54,.42},n):
           r==ExoRegion::snow?Vec{.84,.89,.92}:blend({.42,.30,.15},{.69,.55,.31},n);
  return blend(land*(.70+.39*elevation),{.84,.89,.92},smooth((std::abs(d.y)-.63)*3.2+h*210));
 }
 }return {1,0,1};
}
Vec ExoSurface::detailedColor(Vec d,double footprint)const{
 d=d.unit();Vec base=color(d);
 // Band-limit each octave to the actual angular texel size, so fine
 // procedural color is evaluated, not interpolated from the global map.
 double detail=0.;
 for(int i=0;i<11;++i){
  double frequency=64.*std::pow(2.,i);
  double weight=1.-smooth((frequency*footprint-.25)/.55);
  if(weight<=0.)break;
  detail+=noise(d*frequency,seed+941u+unsigned(i)*31337u)*weight*std::pow(.75,i);
 }
 bool water=ocean()&&base.z>base.x*1.35&&base.z>base.y*1.03;
 double amplitude=water?.025:biome==ExoBiome::gas?.07:.15;
 if(!water&&biome==ExoBiome::desert){
  double dunes=1.-smooth((320.*footprint-.25)/.55);
  detail+=.35*dunes*std::sin(320.*d.x+170.*d.z+4.*noise(d*48.,seed+332));
 }
 return {std::clamp(base.x*(1.+amplitude*detail),0.,1.),std::clamp(base.y*(1.+amplitude*detail),0.,1.),std::clamp(base.z*(1.+amplitude*detail),0.,1.)};
}
// Analytic gradient of the same cubic value-noise lattice; no finite
// differences across cube faces and no tangent-basis discontinuity.
static Vec noiseGradient(Vec p,std::uint32_t seed){
 int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 double ax=p.x-x,ay=p.y-y,az=p.z-z,a=smooth(ax),b=smooth(ay),c=smooth(az);
 double da=6*ax*(1-ax),db=6*ay*(1-ay),dc=6*az*(1-az);Vec g{};
 for(int i=0;i<2;++i)for(int j=0;j<2;++j)for(int k=0;k<2;++k){
  auto h=seed^std::uint32_t(x+i)*374761393u^std::uint32_t(y+j)*668265263u^std::uint32_t(z+k)*2246822519u;
  double v=2*unit(h)-1,wx=i?a:1-a,wy=j?b:1-b,wz=k?c:1-c;
  g=g+Vec{(i?da:-da)*wy*wz,wx*(j?db:-db)*wz,wx*wy*(k?dc:-dc)}*v;
 }return g;
}
ExoMaterial exoMaterial(const ExoSurface& m,Vec d,double footprint){
 d=d.unit();ExoMaterial out;
 switch(m.biome){case ExoBiome::airless:out.roughness=.83;break;case ExoBiome::desert:out.roughness=.89;break;case ExoBiome::ice:out.roughness=.32;break;case ExoBiome::volcanic:out.roughness=.72;break;case ExoBiome::gas:out.roughness=.95;return out;default:out.roughness=.75;break;}
 double strength=m.biome==ExoBiome::ice?.055:.12;
 for(int i=0;i<11;++i){
  double f=64.*std::pow(2.,i),keep=1.-smooth((f*footprint-.25)/.55);
  if(keep<=0.)break;
  out.gradient=out.gradient+noiseGradient(d*f,m.seed+941u+unsigned(i)*31337u)*(strength*keep*std::pow(.77,i));
 }
 out.gradient=out.gradient-d*out.gradient.dot(d);double len=out.gradient.length();if(len>.7)out.gradient=out.gradient*(.7/len);
 double variation=noise(d*97.,m.seed+733)* (1.-smooth((97.*footprint-.25)/.55));
 out.roughness=std::clamp(out.roughness+.14*variation,.12,.98);return out;
}
std::vector<unsigned char> exoMaterialPage(const ExoSurface& m,const Tile& t){
 if(t.face<0||t.face>=6||t.depth<0||t.depth>9||!(t.size>0.))throw std::range_error("Invalid material page");
 std::vector<unsigned char> out;out.reserve(colorPageBytes);double step=t.size/colorResolution;
 auto byte=[](double v){return static_cast<unsigned char>(std::lround(255*std::clamp(v,0.,1.)));};
 for(int y=0;y<colorSide;++y)for(int x=0;x<colorSide;++x){
  auto mat=exoMaterial(m,cubeDirection(t.face,t.u+(x-.5)*step,t.v+(y-.5)*step),step);
  for(double v:{mat.gradient.x,mat.gradient.y,mat.gradient.z})out.push_back(byte(.5+.5*v));out.push_back(byte(mat.roughness));
 }return out;
}
std::vector<unsigned char> exoColorPage(const ExoSurface& m,const Tile& t){
 if(t.face<0||t.face>=6||t.depth<0||t.depth>9||!(t.size>0.))throw std::range_error("Invalid exoplanet color page");
 std::vector<unsigned char> pixels;pixels.reserve(colorPageBytes);
 double step=t.size/colorResolution;
 // One-texel gutters sample the same spherical field across tile boundaries.
 for(int y=0;y<colorSide;++y)for(int x=0;x<colorSide;++x){
  Vec d=cubeDirection(t.face,t.u+(x-.5)*step,t.v+(y-.5)*step);
  Vec c=m.detailedColor(d,step);
  for(double v:{c.x,c.y,c.z})pixels.push_back(static_cast<unsigned char>(std::lround(255*std::clamp(v,0.,1.))));pixels.push_back(255);
 }
 return pixels;
}
std::shared_ptr<const ElevationGrid> exoElevation(const ExoSurface& m){
 if(!m.solid())return {};
 return std::make_shared<const ElevationGrid>(std::function<double(Vec)>([m](Vec p){return m.height(p);}),std::function<double(Vec,double)>([m](Vec p,double bed){return m.waterDepth(p,bed);}));
}
std::vector<unsigned char> exoColorMap(const ExoSurface& m,int w,int h){
 if(w<4||h<2||w>16384||h>8192||w!=2*h)throw std::range_error("Invalid model map dimensions");
 std::vector<unsigned char> pixels;pixels.reserve(std::size_t(w)*h*4);
 for(int y=0;y<h;++y){double lat=pi*(.5-(y+.5)/h),cl=std::cos(lat);
  for(int x=0;x<w;++x){double lon=2*pi*(.5-(x+.5)/w);Vec d{cl*std::cos(lon),std::sin(lat),cl*std::sin(lon)};
   auto c=m.detailedColor(d,2*pi/w);for(double v:{c.x,c.y,c.z})pixels.push_back(static_cast<unsigned char>(std::lround(255*std::clamp(v,0.,1.))));pixels.push_back(255);
  }
 }return pixels;
}

void writeExoColorMap(const ExoSurface& model,int w,std::ostream& out){
 if(w<4||w>16384||w%2)throw std::range_error("Invalid export width");
 int h=w/2;out<<"P6\n"<<w<<" "<<h<<"\n255\n";
 // Four independent row blocks; bounded memory regardless of resolution.
 constexpr int rows=8,workers=4;
 auto block=[&](int first){
  std::vector<unsigned char> data;data.reserve(std::size_t(w)*rows*3);
  for(int y=first;y<std::min(h,first+rows);++y){double lat=pi*(.5-(y+.5)/h),cl=std::cos(lat);
   for(int x=0;x<w;++x){double lon=2*pi*(.5-(x+.5)/w);Vec d{cl*std::cos(lon),std::sin(lat),cl*std::sin(lon)};
    auto col=model.detailedColor(d,2*pi/w);for(double v:{col.x,col.y,col.z})data.push_back(static_cast<unsigned char>(std::lround(255*std::clamp(v,0.,1.))));
   }
  }return data;
 };
 for(int y=0;y<h;y+=rows*workers){
  std::vector<std::future<std::vector<unsigned char>>> jobs;
  for(int k=0;k<workers&&y+k*rows<h;++k)jobs.push_back(std::async(std::launch::async,block,y+k*rows));
  for(auto& job:jobs){auto pixels=job.get();out.write(reinterpret_cast<const char*>(pixels.data()),std::streamsize(pixels.size()));if(!out)throw std::runtime_error("Exoplanet map write failed");}
 }
}
}
