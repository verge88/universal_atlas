#include "atlas/procedural.hpp"
#include "atlas/stellar.hpp"
#include "atlas/system_model.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_set>
#include <queue>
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
void addPlanets(ProceduralPopulation& out,const Object& host,double mass,Random& r,bool streamed=false){
 // Leave AU-scale simulations in the range where double-precision world
 // coordinates can resolve planetary radii; distant galaxy stars are visual samples.
 if((!streamed&&host.distancePc>20000)||r.unit()>.12)return;
 const auto begin=out.objects.size();
 int n=1+int(r.unit()*5);double habitableScale=std::sqrt(std::clamp(host.luminositySolar,.0001,400.));
 double a=std::max(.025,(.35+1.05*r.unit())*habitableScale);double inclination=180*r.unit();
 for(int i=0;i<n;++i){
  auto p=make(host.id+" P"+std::to_string(i+1),Kind::exoplanet,host.position);
  p.hostName=host.id;p.hostRadiusKm=host.radiusKm;p.temperatureK=host.temperatureK;
  p.orbitAu=a;p.periodDays=365.25*std::sqrt(a*a*a/mass);p.eccentricity=.16*r.unit();
  p.inclinationDeg=std::clamp(inclination+3*r.signedUnit(),0.,180.);
  p.radiusKm=6371*(a>1.8*habitableScale&&r.unit()<.36?3+7*r.unit():.45+1.8*r.unit());
  p.note="Fictional planetary system; illustrative orbit and surface.";
  out.objects.push_back(std::move(p));++out.counts.planets;
  a*=1.8+.6*r.unit();
 }
 std::vector<Object> planets(out.objects.begin()+begin,out.objects.end());
 auto architecture=modelSystem(host,planets);
 for(std::size_t i=0;i<planets.size()&&i<architecture.planets.size();++i){
  auto& detail=architecture.planets[i];planets[i].rotationDays=out.objects[begin+i].rotationDays=detail.rotationDays;
  planets[i].axialTiltDeg=out.objects[begin+i].axialTiltDeg=detail.tiltDeg;
 }
 for(auto& body:materializeSystem(host,planets)){
  if(body.localBody->role==LocalBodyRole::moon)++out.counts.moons;else if(body.localBody->role==LocalBodyRole::companion)++out.counts.companions;else ++out.counts.smallBodies;
  out.objects.push_back(std::move(body));
 }
}
}
ProceduralPopulation generateUniverse(const std::vector<Object>& observed,std::uint64_t seed,bool legacyExternalStars){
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
 // The interactive atlas uses the galaxy explorer as the authoritative
 // external stellar population. Retain the old sampler only for compatibility
 // with callers explicitly using the legacy standalone generator.
 if(!legacyExternalStars)return out;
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

namespace {
std::uint64_t galaxyId(const std::string& id){std::uint64_t s=0x9e3779b97f4a7c15ULL;for(unsigned char ch:id)s=mix(s^ch);return s?s:1;}
SectorKey fineKey(Vec p){return {0,int(std::floor(p.x/2.)),int(std::floor(p.y/2.)),int(std::floor(p.z/2.))};}
}
SectorStream::SectorStream(const std::vector<Object>& catalog,std::uint64_t seed,bool legacyExternalStars):seed_(seed){
 galaxies_.push_back({0,world({8200,0,0}),16000.,true,4.,pole,gx,gy});
 for(const auto& o:catalog){
  if(o.kind==Kind::star&&!isProcedural(o)&&o.distancePc<100000.)occupied_.insert(fineKey(o.position));
  if(legacyExternalStars&&o.kind==Kind::galaxy&&o.id!="Milky Way"&&o.distancePc>100000.&&o.distancePc<1.42e10)
  {
   SectorGalaxy g{galaxyId(o.id),o.position,o.extentPc>0?std::clamp(o.extentPc,300.,50000.):10000.,false,o.morphology==99?4.:o.morphology};
   Random r{g.id};g.normal=Vec{r.signedUnit(),r.signedUnit(),r.signedUnit()}.unit();if(g.normal.length()==0)g.normal={0,1,0};
   g.right=g.normal.cross(std::abs(g.normal.y)<.9?Vec{0,1,0}:Vec{1,0,0}).unit();g.up=g.normal.cross(g.right).unit();
   galaxies_.push_back(g);
  }
 }
 std::sort(galaxies_.begin()+1,galaxies_.end(),[](const auto& a,const auto& b){return a.id<b.id;});
}
std::optional<SectorGalaxy> SectorStream::nearest(Vec p)const{
 const SectorGalaxy* best=nullptr;double score=1.;
 for(const auto& g:galaxies_){
  Vec q=p-g.center;double d=q.length()/g.radius;
  if(g.home){Vec local=galactic(q);d=std::max(std::hypot(local.x,local.y)/g.radius,std::abs(local.z)/2200.);}
  if(d<score){score=d;best=&g;}
 }
 return best?std::optional<SectorGalaxy>(*best):std::nullopt;
}
SectorKey SectorStream::key(const SectorGalaxy& g,Vec p)const{
 auto q=cell(p-g.center,sectorSizePc);return {g.id,q.x,q.y,q.z};
}
ProceduralPopulation SectorStream::generate(const SectorGalaxy& g,SectorKey k)const{
 ProceduralPopulation out;Cell q{k.x,k.y,k.z};Random rng{cellSeed(q,seed_^mix(k.galaxy)^0x534543544f52ULL)};
 Vec center=g.center+Vec{(k.x+.5)*sectorSizePc,(k.y+.5)*sectorSizePc,(k.z+.5)*sectorSizePc};
 Vec rel=center-g.center;double density=.04;
 if(g.home){auto p=galactic(rel);double rad=std::hypot(p.x,p.y);if(rad>g.radius||std::abs(p.z)>2200.)return out;
  density=.09*std::exp((8200.-rad)/5200.)*(.85*std::exp(-std::abs(p.z)/320.)+.15*std::exp(-std::abs(p.z)/1100.));
 }else{double r=rel.length()/g.radius;if(r>1.)return out;density=.035*std::exp(-2.2*r)+.015;}
 // Keep all legacy candidate IDs, while adding density-dependent candidates
 // in the denser structural components. Existing stars retain their seed.
 density=std::max(density,.18*galacticDensity(g,center).stars());
 double expected=std::min(double(sectorStarLimit),density*sectorSizePc*sectorSizePc*sectorSizePc);
 int n=int(expected);if(rng.unit()<expected-n)++n;
 for(int i=0;i<n;++i){
  Random r{mix(rng.state^std::uint64_t(i+1))};Vec p=g.center+jitter(q,sectorSizePc,r);
  // Keep the observed solar neighbourhood and known 2pc survey cells clean.
  if(p.length()<30.||(g.home&&occupied_.contains(fineKey(p))))continue;
  std::string id="PGS "+std::to_string(k.galaxy)+"/"+cellName(q)+"/"+std::to_string(i);
  double mass;auto o=star(id,p,r,mass);o.note="Fictional streamed stellar sector; stable model ID.";
  addPlanets(out,o,mass,r,true);out.objects.push_back(std::move(o));++out.counts.stars;
 }
 return out;
}
bool SectorStream::update(Vec observer,bool enabled,std::optional<Vec> pin){
 std::map<SectorKey,SectorGalaxy> wanted;
 if(enabled){
  if(auto g=nearest(observer)){auto center=key(*g,observer);
   for(int z=-1;z<=1;++z)for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)wanted.emplace(SectorKey{g->id,center.x+x,center.y+y,center.z+z},*g);
  }
  if(pin)if(auto g=nearest(*pin))wanted.emplace(key(*g,*pin),*g);
 }
 bool changed=false;
 for(auto it=resident_.begin();it!=resident_.end();){if(!wanted.contains(it->first)){it=resident_.erase(it);changed=true;}else ++it;}
 for(auto& [k,g]:wanted)if(!resident_.contains(k)){resident_.emplace(k,generate(g,k));changed=true;}
 return changed;
}
ProceduralPopulation SectorStream::population()const{
 ProceduralPopulation p;for(const auto& [key,sector]:resident_){(void)key;p.counts.stars+=sector.counts.stars;p.counts.planets+=sector.counts.planets;p.counts.moons+=sector.counts.moons;p.counts.companions+=sector.counts.companions;p.counts.smallBodies+=sector.counts.smallBodies;
  p.objects.insert(p.objects.end(),sector.objects.begin(),sector.objects.end());}
 return p;
}

GalacticDensity galacticDensity(const SectorGalaxy& g,Vec p){
 GalacticDensity f;if(!(g.radius>0))return f;
 Vec q=(p-g.center)/g.radius;double x=q.dot(g.right),y=q.dot(g.up),z=q.dot(g.normal);
 double r=std::hypot(x,y),s=std::hypot(r,z);
 if(r>1.||s>1.12)return f;
 double edge=std::clamp((1.06-s)/.06,0.,1.);
 if(g.morphology<0){
  double e=std::hypot(r,z*1.5);f.bulge=2.8*std::exp(-e*7.);f.halo=.09*std::exp(-e*2.7);
 }else{
  double angle=std::atan2(y,x),arms=2.+(g.id%3==0?2.:0.);
  double spiral=.5+.5*std::cos(arms*(angle-1.6*std::log(std::max(.025,r)))+double(g.id%101)*.063);
  double lane=std::pow(spiral,5.),vertical=.85*std::exp(-std::abs(z)/.022)+.15*std::exp(-std::abs(z)/.085);
  f.disk=1.6*std::exp(-r*3.1)*vertical*(.40+1.6*lane);
  f.bulge=4.*std::exp(-std::hypot(r,z*1.9)*12.);
  f.halo=.07*std::exp(-s*4.);
  double knots=.5+.5*std::sin(35*x+7*std::sin(21*y))*std::cos(39*y+5*std::sin(17*x));
  f.cluster=.48*std::pow(knots,10.)*lane*std::exp(-r*2.)*std::exp(-std::abs(z)/.035);
  f.dust=.9*lane*std::exp(-r*1.8)*std::exp(-std::abs(z)/.018);
 }
 f.disk*=edge;f.bulge*=edge;f.halo*=edge;f.cluster*=edge;f.dust*=edge;return f;
}
double virtualStarCount(const SectorGalaxy& g){
 if(g.home)return 1e11;
 return std::clamp(6e10*std::pow(std::max(1.,g.radius)/12000.,2.2)*(g.morphology<0?1.5:1.),1e7,2e12);
}
GalacticLod galaxyLod(const SectorGalaxy& g,Vec observer,std::size_t budget){
 GalacticLod out;if(!(g.radius>0)||budget==0)return out;budget=std::min<std::size_t>(budget,8192);
 out.virtualStars=virtualStarCount(g);
 struct Node{Vec center;double half,weight;std::uint64_t id;};
 // All child masses sum to their parent, even when the density is sampled.
 auto weight=[&](Vec p,double h){
  double w=galacticDensity(g,p).stars()*2.;
  for(int k=0;k<8;++k){Vec q=p+Vec{(k&1)?.55:-.55,(k&2)?.55:-.55,(k&4)?.55:-.55}*h;w+=galacticDensity(g,q).stars();}
  return w;
 };
 auto near=[&](const Node& n){
  Vec q=n.center-observer;double h=n.half;
  return std::abs(q.x)<h+40.&&std::abs(q.y)<h+40.&&std::abs(q.z)<h+40.;
 };
 auto score=[&](const Node& n){
  double d=std::max(1.,(n.center-observer).length()-n.half*1.732);
  return (near(n)?1e5:0.)+n.half/d;
 };
 auto cmp=[&](const Node& a,const Node& b){double x=score(a),y=score(b);return x==y?a.id>b.id:x<y;};
 std::priority_queue<Node,std::vector<Node>,decltype(cmp)> queue(cmp);
 queue.push({g.center,g.radius*1.12,out.virtualStars,1});
 std::vector<Node> leaves;leaves.reserve(budget);
 while(!queue.empty()){
  auto n=queue.top();queue.pop();
  if(n.half>8.&&leaves.size()+queue.size()+8<=budget&&(near(n)||score(n)>.075)){
   std::array<Node,8> children{};std::array<double,8> weights{};double sum=0.;
   for(int k=0;k<8;++k){
    auto p=n.center+Vec{(k&1)?.5:-.5,(k&2)?.5:-.5,(k&4)?.5:-.5}*n.half;
    children[k]={p,n.half*.5,0,(n.id<<3)|std::uint64_t(k)};weights[k]=weight(p,n.half*.5);sum+=weights[k];
   }
   if(sum>0.){for(int k=0;k<8;++k)if(weights[k]>0){children[k].weight=n.weight*weights[k]/sum;queue.push(children[k]);}continue;}
  }
  leaves.push_back(n);
 }
 std::sort(leaves.begin(),leaves.end(),[](auto a,auto b){return a.id<b.id;});
 for(auto n:leaves){
  out.cells.push_back({n.center,n.half,n.weight,n.id});
  // Exclude the whole fine-stream neighbourhood conservatively. Unresolved
  // near cells are counted but not drawn as bright impostor stars.
  if(near(n)){out.localStars+=n.weight;continue;}
  out.representedStars+=n.weight;
  Random r{mix(g.id^n.id^0x4c4f4447414cULL)};Vec p=n.center;double best=galacticDensity(g,p).stars();
  for(int i=0;i<8;++i){Vec q=n.center+Vec{r.signedUnit(),r.signedUnit(),r.signedUnit()}*(n.half*.9);double w=galacticDensity(g,q).stars();if(w>best){p=q;best=w;}}
  auto f=galacticDensity(g,p);auto o=make("PGA "+std::to_string(g.id)+"/"+std::to_string(n.id),Kind::star,p);
  o.modelPopulation=n.weight;o.radiusKm=0;o.temperatureK=4200.+2800.*f.disk/std::max(.001,f.stars());
  // Display-only luminosity proxy with bounded per-cell energy; not a measured magnitude.
  o.absoluteMagnitude=4.83-2.5*std::log10(std::clamp(n.weight*.12*std::exp(-2.5*f.dust),.01,2e5));
  o.note="Unresolved statistical galaxy cell, not an individual star";
  out.points.push_back(std::move(o));
 }
 return out;
}
GalacticLod SectorStream::hierarchy(Vec observer,std::size_t budget)const{
 auto g=nearest(observer);return g?galaxyLod(*g,observer,budget):GalacticLod{};
}
}
