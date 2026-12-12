#include "atlas/procedural.hpp"
#include "atlas/stellar.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_set>
namespace ua {
namespace {
std::uint64_t mix(std::uint64_t x){x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);}
struct Random{
 std::uint64_t state;
 double unit(){state+=0x9e3779b97f4a7c15ULL;return double(mix(state)>>11)*0x1.0p-53;}
 double signedUnit(){return 2*unit()-1;}
};
struct Cell{int x,y,z;bool operator==(const Cell&)const=default;};
struct CellHash{std::size_t operator()(Cell c)const{return std::size_t(mix(std::uint32_t(c.x))^mix(std::uint64_t(std::uint32_t(c.y))+0x12345678ULL)^mix(std::uint64_t(std::uint32_t(c.z))+0x87654321ULL));}};
std::uint64_t cellSeed(Cell c,std::uint64_t seed){return mix(seed^CellHash{}(c));}
Cell cell(Vec p,double size){return {int(std::floor(p.x/size)),int(std::floor(p.y/size)),int(std::floor(p.z/size))};}
std::string cellName(Cell c){return std::to_string(c.x)+"/"+std::to_string(c.y)+"/"+std::to_string(c.z);}
const Vec pole=cartesian(192.85948,27.12825,1);
const Vec toward=cartesian(266.4051,-28.936175,1);
const Vec gx=(toward-pole*toward.dot(pole)).unit(),gy=pole.cross(gx).unit();
Vec galactic(Vec p){return {p.dot(gx),p.dot(gy),p.dot(pole)};}
Vec world(Vec p){return gx*p.x+gy*p.y+pole*p.z;}
Vec jitter(Cell c,double size,Random& r){return {(c.x+r.unit())*size,(c.y+r.unit())*size,(c.z+r.unit())*size};}
Object make(std::string id,Kind kind,Vec p){
 Object o;o.id=std::move(id);o.name=o.id;o.kind=kind;o.position=p;o.distancePc=p.length();
 o.ra=std::atan2(-p.z,p.x)*180/pi;if(o.ra<0)o.ra+=360;
 o.dec=std::asin(std::clamp(p.y/o.distancePc,-1.,1.))*180/pi;
 o.source="Procedural / synthetic";o.note="Fictional statistical model; not an observed object.";
 return o;
}
Object star(std::string id,Vec p,Random& r,double& mass){
 Object o=make(std::move(id),Kind::star,p);
 // Broken power-law-like mass sample: low-mass stars dominate; rare hot stars.
 const double q=r.unit();
 mass=q<.76?.08+.42*std::pow(r.unit(),1.7):q<.96?.5+1.0*r.unit():1.5+8*std::pow(r.unit(),3);
 double radius=std::pow(mass,mass<1?.8:.65);
 o.radiusKm=solarRadiusKm*radius;
 o.luminositySolar=mass<.43?.23*std::pow(mass,2.3):std::pow(mass,3.8);
 o.temperatureK=solarTemperature*std::pow(o.luminositySolar/(radius*radius),.25);
 o.absoluteMagnitude=4.83-2.5*std::log10(o.luminositySolar);
 o.apparentMagnitude=o.absoluteMagnitude+5*std::log10(o.distancePc/10.);
 return o;
}
void addPlanets(ProceduralPopulation& out,const Object& host,double mass,Random& r){
 // Leave AU-scale simulations in the range where double-precision world
 // coordinates can resolve planetary radii; distant galaxy stars are visual samples.
 if(host.distancePc>20000||r.unit()>.12)return;
 int n=1+int(r.unit()*5);double a=.12+.4*r.unit();double inclination=180*r.unit();
 for(int i=0;i<n;++i){
  auto p=make(host.id+" P"+std::to_string(i+1),Kind::exoplanet,host.position);
  p.hostName=host.id;p.hostRadiusKm=host.radiusKm;p.temperatureK=host.temperatureK;
  p.orbitAu=a;p.periodDays=365.25*std::sqrt(a*a*a/mass);p.eccentricity=.16*r.unit();
  p.inclinationDeg=std::clamp(inclination+3*r.signedUnit(),0.,180.);
  p.radiusKm=6371*(a>1.8&&r.unit()<.3?3+7*r.unit():.45+1.8*r.unit());
  p.note="Fictional planetary system; illustrative orbit and surface.";
  out.objects.push_back(std::move(p));++out.counts.planets;
  a*=1.8+.6*r.unit();
 }
}
}
ProceduralPopulation generateUniverse(const std::vector<Object>& observed,std::uint64_t seed){
 ProceduralPopulation out;out.objects.reserve(160000);
 std::unordered_set<Cell,CellHash> occupiedStars;
 constexpr double starCell=250.;
 for(const auto& o:observed)if(!isProcedural(o)&&o.kind==Kind::star&&o.distancePc<100000)
  occupiedStars.insert(cell(galactic(o.position),starCell));
 // Sparse samples of the Milky Way disk, bulge and thick disk, in the
 // equatorial J2000 frame. Occupied survey voxels are never populated.
 for(int x=-35;x<95;++x)for(int y=-64;y<64;++y)for(int z=-8;z<=8;++z){
  Cell c{x,y,z};if(occupiedStars.contains(c))continue;
  Random r{cellSeed(c,seed^0x53544152ULL)};
  Vec center{(x+.5)*starCell,(y+.5)*starCell,(z+.5)*starCell};
  double dx=center.x-8200,rad=std::hypot(dx,center.y),height=std::abs(center.z);
  if(rad>16000)continue;
  double angle=std::atan2(center.y,dx),arm=.55+.45*std::cos(4*(angle-.7*std::log(std::max(500.,rad)/5000.)));
  double density=3.0*std::exp(-rad/4300.)*(.86*std::exp(-height/330.)+.14*std::exp(-height/1100.))*(.45+.55*arm)+1.8*std::exp(-std::hypot(rad,height*1.7)/1100.);
  int n=int(density);if(r.unit()<density-n)++n;
  // Empty cells are a model gap, not proof the actual survey is complete.
  for(int k=0;k<n;++k){
   Vec p=world(jitter(c,starCell,r));if(p.length()<100)continue;
   std::string id="PG STAR "+cellName(c)+"/"+std::to_string(k);
   double mass;auto o=star(id,p,r,mass);
   addPlanets(out,o,mass,r);out.objects.push_back(std::move(o));++out.counts.stars;
  }
  if(n>0&&height<500&&r.unit()<.045){
   Vec p=world(jitter(c,starCell,r));if(p.length()>100){
    bool nebula=r.unit()<.7;auto o=make(std::string(nebula?"PG NEBULA ":"PG CLUSTER ")+cellName(c),nebula?Kind::nebula:Kind::cluster,p);
    o.extentPc=nebula?2+25*r.unit():1+12*r.unit();out.objects.push_back(std::move(o));
    if(nebula)++out.counts.nebulae;else ++out.counts.clusters;
   }
  }
 }
 // Multi-resolution concentric shells. A correlated analytic density field
 // produces filament-like structures and voids, not an observational map.
 struct Shell{double inner,outer,step;int tier;};
 constexpr Shell shells[]={{2e6,1e8,5e6,0},{1e8,1e9,5e7,1},{1e9,1.42e10,4e8,2}};
 for(auto shell:shells){
  std::unordered_set<Cell,CellHash> occupied;
  for(const auto& o:observed)if(!isProcedural(o)&&extragalactic(o.kind)&&o.distancePc>=shell.inner&&o.distancePc<shell.outer)
   occupied.insert(cell(o.position,shell.step));
  const int range=int(std::ceil(shell.outer/shell.step));
  for(int x=-range;x<range;++x)for(int y=-range;y<range;++y)for(int z=-range;z<range;++z){
   Cell c{x,y,z};if(occupied.contains(c))continue;
   Random r{cellSeed(c,seed^mix(0x47414cULL+shell.tier))};
   Vec p=jitter(c,shell.step,r);double d=p.length();if(d<shell.inner||d>=shell.outer)continue;
   double a=.27*x+.19*y+.15*z,b=.21*y-.12*x+.22*z;
   double f=std::abs(std::sin(a+.8*std::sin(.13*z)))+std::abs(std::sin(b+.7*std::cos(.16*x)));
   double probability=.025+.42*std::exp(-f*f*2.7);
   if(r.unit()>probability)continue;
   auto o=make("PG GALAXY "+std::to_string(shell.tier)+"/"+cellName(c),Kind::galaxy,p);
   o.extentPc=2500+18000*std::pow(r.unit(),1.7);o.morphology=r.unit()<.28?-4.:2.+5*r.unit();
   o.note="Synthetic cosmic-web sample; model comoving position and galaxy morphology.";
   out.objects.push_back(std::move(o));++out.counts.galaxies;
  }
 }
 // Populate a bounded set of nearby galaxies with individually navigable
 // star samples. The observed galaxy itself remains untouched.
 std::vector<const Object*> galaxies;
 for(const auto& o:observed)if(!isProcedural(o)&&o.kind==Kind::galaxy&&o.distancePc>1e5&&o.distancePc<3e7)galaxies.push_back(&o);
 for(const auto& o:out.objects)if(o.kind==Kind::galaxy&&o.distancePc<3e7)galaxies.push_back(&o);
 std::sort(galaxies.begin(),galaxies.end(),[](auto a,auto b){return a->distancePc!=b->distancePc?a->distancePc<b->distancePc:a->id<b->id;});
 if(galaxies.size()>32)galaxies.resize(32);
 // Copy descriptors before append, since pointers into out.objects may move.
 std::vector<Object> hosts;for(auto g:galaxies)hosts.push_back(*g);
 for(const auto& g:hosts){
  std::uint64_t h=seed;for(unsigned char ch:g.id)h=mix(h^ch);Random r{h};
  double extent=g.extentPc>0?std::clamp(g.extentPc,300.,50000.):10000.;
  Vec normal{r.signedUnit(),r.signedUnit(),r.signedUnit()};normal=normal.unit();
  Vec right=normal.cross(Vec{0,1,0}).unit();if(right.length()<.1)right=normal.cross(Vec{1,0,0}).unit();
  Vec up=normal.cross(right).unit();
  for(int k=0;k<256;++k){
   double angle=2*pi*r.unit(),radius=extent*std::pow(r.unit(),1.6);
   Vec p=g.position+right*(radius*std::cos(angle))+up*(radius*std::sin(angle))+normal*(extent*.06*r.signedUnit());
   double mass;auto o=star("PG STAR "+g.id+" /"+std::to_string(k),p,r,mass);
   o.note="Fictional stellar sample inside model of "+g.id+"; not observed.";
   out.objects.push_back(std::move(o));++out.counts.stars;
  }
 }
 return out;
}
}
