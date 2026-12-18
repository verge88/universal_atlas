#include "atlas/galaxy.hpp"
#include "atlas/stellar.hpp"
#include "atlas/system_model.hpp"
#include "atlas/exoplanet.hpp"
#include <algorithm>
#include <charconv>
#include <queue>
#include <stdexcept>
namespace ua {
namespace {
constexpr int grid=32;
constexpr double extent=1.3, halfCell=extent/grid;
std::uint64_t hash(std::uint64_t x){
 x+=0x9e3779b97f4a7c15ULL;x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
 x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);
}
double random(std::uint64_t x){return double(hash(x)>>11)/9007199254740992.;}
double density(DeepKind kind,Vec p,const DeepStructure& model){
 double r=std::hypot(p.x,p.z),s=p.length(),y=std::abs(p.y);
 if(s>=extent)return 0;
 auto a=model.axes;
 if(kind==DeepKind::elliptical)return std::exp(-4*Vec{p.x/(.74*a.x),p.y/(.38*a.y),p.z/(.55*a.z)}.length());
 if(kind==DeepKind::irregular)return std::exp(-2.8*std::hypot(p.x/a.x,p.z/a.z)-8*y/a.y)*(.55+.45*std::cos(9*p.x+5*p.z+model.phase)*std::cos(7*p.z));
 double arm=std::pow(.5+.5*std::cos(model.arms*(std::atan2(p.z,p.x)-spiralTurn(model,r))+model.phase),model.light.y);
 return std::exp(-3.2*r/a.x-25*y/a.y)*(.25+2.4*arm)+6*model.light.x*std::exp(-10*s);
}
Vec childCenter(Vec c,double h,int i){return c+Vec{i&1?h:-h,i&2?h:-h,i&4?h:-h};}
std::uint64_t childCount(std::uint64_t n,int i){return n/8+(std::uint64_t(i)<n%8?1:0);}
double boxDistance(Vec a,Vec c,double h){Vec p=a-c;return Vec{std::max(0.,std::abs(p.x)-h),std::max(0.,std::abs(p.y)-h),std::max(0.,std::abs(p.z)-h)}.length();}
}
GalaxyProfile galaxyProfile(std::string_view id){
 // Approximate illustrative populations, not measured individual star counts.
 if(id=="Andromeda (M31)")return {DeepKind::spiral,34000,1000000000000ULL,5};
 if(id=="Triangulum (M33)")return {DeepKind::spiral,15000,40000000000ULL,2};
 if(id=="Large Magellanic Cloud")return {DeepKind::irregular,7000,30000000000ULL,16};
 if(id=="Small Magellanic Cloud")return {DeepKind::irregular,4300,3000000000ULL,8};
 if(id=="Milky Way")return {DeepKind::spiral,15330,200000000000ULL,0};
 if(id=="M87")return {DeepKind::elliptical,60000,1000000000000ULL,.4};
 if(id=="Centaurus A")return {DeepKind::elliptical,50000,100000000000ULL,1.5};
 if(id=="M81")return {DeepKind::spiral,25000,250000000000ULL,.8};
 auto seed=deepSeed(id);
 return {DeepKind(seed%3),10000.+double(seed%20001),10000000000ULL+std::uint64_t(seed%191)*1000000000ULL,0};
}
GalaxyProfile galaxyProfile(const Object& galaxy){
 auto p=galaxyProfile(std::string_view(galaxy.id));
 if(galaxy.morphology!=99&&std::isfinite(galaxy.morphology)){
  p.kind=galaxy.morphology<0?DeepKind::elliptical:galaxy.morphology>=9?DeepKind::irregular:DeepKind::spiral;
 }
 if(galaxy.extentPc>0&&std::isfinite(galaxy.extentPc)){
  p.radiusPc=std::clamp(galaxy.extentPc,300.,100000.);
  // Keep the curated population estimates; otherwise infer a coarse size-based population.
  if(p.photoFovDeg==0&&galaxy.id!="Milky Way")p.population=std::uint64_t(std::clamp(6e10*std::pow(p.radiusPc/12000.,2.2)*(p.kind==DeepKind::elliptical?1.5:1.),1e7,2e12));
 }
 return p;
}
namespace {
Camera orientedCamera(Camera c,Vec position,double speed,Vec forward,Vec up){
 c.position=position;c.speed=speed;
 // Set angles directly: the frame transform may produce a nearly polar view.
 // Avoid cancellation from adding a unit vector to a distant world position.
 forward=forward.unit();
 c.yaw=std::atan2(forward.x,forward.z);
 c.pitch=std::clamp(std::atan2(forward.y,std::hypot(forward.x,forward.z)),-pi/2+1e-10,pi/2-1e-10);
 c.alignUp(up);
 return c;
}
}
GalaxyFrame galaxyFrame(const Object& galaxy,double radiusPc){
 GalaxyFrame frame;frame.center=galaxy.position;frame.radiusPc=std::max(1.,radiusPc);
 Vec outward=(galaxy.position*-1.).unit();if(outward.length()==0)outward={0,1,0};
 Vec north=Vec{0,1,0}-outward*outward.y;
 if(north.length()<1e-8)north=Vec{0,0,1}-outward*outward.z;
 frame.y=outward;frame.z=north.unit()*-1.;frame.x=frame.y.cross(frame.z).unit();
 if(galaxy.id=="Milky Way"){
  frame.y=cartesian(192.85948,27.12825,1.).unit();
  Vec toward=cartesian(266.4051,-28.936175,1.);
  frame.x=(toward-frame.y*toward.dot(frame.y)).unit();frame.z=frame.x.cross(frame.y).unit();
 }
 return frame;
}
Camera GalaxyFrame::enter(const Camera& world)const{
 return orientedCamera(world,localPosition(world.position),world.speed/radiusPc,localDirection(world.forward()),localDirection(world.up()));
}
Camera GalaxyFrame::leave(const Camera& local)const{
 return orientedCamera(local,worldPosition(local.position),local.speed*radiusPc,worldDirection(local.forward()),worldDirection(local.up()));
}
bool enterGalaxyDistance(const GalaxyFrame& frame,Vec world){return frame.localPosition(world).length()<=galaxyEnterRadius;}
bool leaveGalaxyDistance(Vec local){return local.length()>=galaxyExitRadius;}
double galaxyLocalWeight(double distance){double t=std::clamp((1.65-distance)/.5,0.,1.);return t*t*(3.-2.*t);}
Camera galaxyExitCamera(const GalaxyFrame& frame,const Camera& local,bool forceOutside){
 Camera c=local;
 if(forceOutside&&!leaveGalaxyDistance(c.position)){
  Vec outward=c.position.unit();if(outward.length()==0)outward=c.forward()*-1.;
  c.position=outward*(galaxyExitRadius+.1);c.speed=std::max(.1,c.speed);
  c.lookAt({});c.alignUp({0,0,-1});
 }
 return frame.leave(c);
}
std::optional<double> galaxySystemEntry(Vec from,Vec to,Vec host,double radiusPc){
 if(!(radiusPc>0.)||!std::isfinite(radiusPc))return {};
 Vec a=from-host,b=to-from;
 if(a.length()<=radiusPc)return 0.;
 double length=b.length();if(!(length>0.)||!std::isfinite(length))return {};
 Vec direction=b/length;double projection=-a.dot(direction);
 if(projection<0.)return {};
 // Use the perpendicular vector rather than subtracting squared long
 // distances, which loses accuracy on high-speed passes.
 Vec perpendicular=a+direction*projection;
 double impact=perpendicular.length();if(impact>radiusPc)return {};
 double distance=projection-std::sqrt(std::max(0.,radiusPc*radiusPc-impact*impact));
 if(distance<0.||distance>length)return {};
 return std::clamp(distance/length,0.,1.);
}
Camera galaxyPlanetEnter(const Camera& host,const Object& planet,double jd){
 constexpr double scale=auKm*pcAu*1000.;
 return orientedCamera(host,exoBodyVector(planet,jd,host.position-exoplanetOffsetAt(planet,jd))*scale,host.speed*scale,
  exoBodyVector(planet,jd,host.forward()),exoBodyVector(planet,jd,host.up()));
}
Camera galaxyPlanetLeave(const Camera& local,const Object& planet,double jd){
 constexpr double scale=auKm*pcAu*1000.;
 return orientedCamera(local,exoplanetOffsetAt(planet,jd)+exoWorldVector(planet,jd,local.position/scale),local.speed/scale,
  exoWorldVector(planet,jd,local.forward()),exoWorldVector(planet,jd,local.up()));
}
std::vector<Object> galaxyStarSystem(const Object& primary){
 if(primary.kind!=Kind::star||primary.id.empty()||primary.luminositySolar<=0)return {};
 Object host=primary;host.temperatureK=stellarTemperature(host);host.radiusKm=estimatedRadiusPc(host)*auKm*pcAu;
 host.distancePc=host.position.length();
 if(!(host.radiusKm>0&&host.temperatureK>0))return {};
 std::uint64_t state=0x47414c4158595359ULL;
 for(unsigned char c:host.id)state=hash(state^c);
 auto next=[&](){return random(++state);};
 const double mass=std::clamp(std::pow(host.luminositySolar,1./3.8),.08,30.);
 const double hab=std::sqrt(std::clamp(host.luminositySolar,.0001,400.));
 const double inner=std::max(.025,host.radiusKm/auKm*8.);
 double a=std::max(inner,hab*(.25+.75*next()));
 double inc=8.+164.*next();
 // Illustrative 1-6 primary planets per explored star, not an occurrence-rate claim.
 const int n=1+int(next()*6);
 std::vector<Object> planets;planets.reserve(n);
 for(int i=0;i<n;++i){
  Object p;p.id=host.id+" P"+std::to_string(i+1);p.name=p.id;p.kind=Kind::exoplanet;
  p.source="Procedural / synthetic";p.note="Illustrative planet around a virtual galaxy star";
  p.hostName=host.id;p.hostRadiusKm=host.radiusKm;p.temperatureK=host.temperatureK;
  p.position=host.position;p.distancePc=host.distancePc;
  p.orbitAu=a;p.periodDays=365.25*std::sqrt(a*a*a/mass);p.eccentricity=.12*next();
  p.inclinationDeg=std::clamp(inc+4.*(next()-.5),0.,180.);
  p.radiusKm=6371.*(a>1.8*hab&&next()<.36?3.+7.*next():.45+1.8*next());
  planets.push_back(std::move(p));a*=1.8+.6*next();
 }
 auto model=modelSystem(host,planets);
 for(std::size_t i=0;i<planets.size()&&i<model.planets.size();++i){
  planets[i].rotationDays=model.planets[i].rotationDays;
  planets[i].axialTiltDeg=model.planets[i].tiltDeg;
 }
 auto extra=materializeSystem(host,planets);
 std::vector<Object> out;out.reserve(1+planets.size()+extra.size());out.push_back(std::move(host));
 for(auto& p:planets)out.push_back(std::move(p));
 for(auto& p:extra)out.push_back(std::move(p));
 return out;
}
namespace {
double axisCoordinate(Vec p,int axis){return axis==0?p.x:axis==1?p.y:p.z;}
}
void GalaxyCatalogIndex::partition(std::size_t first,std::size_t last,int axis){
 if(last-first<2)return;
 auto mid=first+(last-first)/2;
 std::nth_element(points_.begin()+first,points_.begin()+mid,points_.begin()+last,[axis](const auto& a,const auto& b){
  double x=axisCoordinate(a.position,axis),y=axisCoordinate(b.position,axis);
  return x==y?a.index<b.index:x<y;
 });
 partition(first,mid,(axis+1)%3);partition(mid+1,last,(axis+1)%3);
}
void GalaxyCatalogIndex::reset(const GalaxyFrame& frame,const std::vector<Object>& catalog,std::size_t count){
 points_.clear();count=std::min(count,catalog.size());
 for(std::size_t i=0;i<count;++i){
  const auto& o=catalog[i];
  if(o.kind!=Kind::star||isProcedural(o)||o.modelPopulation>0)continue;
  Vec p=frame.localDirection(o.position-frame.center);
  if(p.length()<=frame.radiusPc*1.3)points_.push_back({p,i});
 }
 partition(0,points_.size(),0);
}
bool GalaxyCatalogIndex::occupied(Vec p,double r2,std::size_t first,std::size_t last,int axis)const{
 if(first==last)return false;
 auto mid=first+(last-first)/2;Vec d=points_[mid].position-p;
 if(d.dot(d)<=r2)return true;
 double delta=axisCoordinate(d,axis);int next=(axis+1)%3;
 if(delta>=0)return occupied(p,r2,first,mid,next)||(delta*delta<=r2&&occupied(p,r2,mid+1,last,next));
 return occupied(p,r2,mid+1,last,next)||(delta*delta<=r2&&occupied(p,r2,first,mid,next));
}
bool GalaxyCatalogIndex::occupied(Vec p,double radius)const{return radius>=0&&occupied(p,radius*radius,0,points_.size(),0);}
std::vector<GalaxyCatalogPoint> GalaxyCatalogIndex::nearby(Vec observer,std::size_t budget,double radius)const{
 std::vector<GalaxyCatalogPoint> out;if(!budget||radius<0)return out;
 budget=std::min<std::size_t>(budget,8192);
 std::priority_queue<std::pair<double,std::size_t>> heap;
 const double maxDistance=radius*radius;
 auto search=[&](auto&& self,std::size_t first,std::size_t last,int axis)->void{
  if(first==last)return;
  auto mid=first+(last-first)/2;Vec d=points_[mid].position-observer;double d2=d.dot(d);
  auto candidate=std::pair{d2,mid};
  if(d2<=maxDistance&&(heap.size()<budget||candidate<heap.top())){if(heap.size()==budget)heap.pop();heap.push(candidate);}
  double delta=axisCoordinate(d,axis);int next=(axis+1)%3;
  if(delta>=0)self(self,first,mid,next);else self(self,mid+1,last,next);
  double limit=heap.size()==budget?heap.top().first:maxDistance;
  if(delta*delta<=limit){if(delta>=0)self(self,mid+1,last,next);else self(self,first,mid,next);}
 };
 search(search,0,points_.size(),0);out.resize(heap.size());
 for(std::size_t n=out.size();n>0;--n){out[n-1]=points_[heap.top().second];heap.pop();}
 return out;
}
std::optional<GalaxyCatalogPoint> GalaxyCatalogIndex::find(const std::vector<Object>& catalog,std::string_view id)const{
 auto q=lowercase(std::string(id));if(q.empty())return {};
 for(const auto& p:points_)if(p.index<catalog.size()&&lowercase(catalog[p.index].id)==q)return p;
 for(const auto& p:points_)if(p.index<catalog.size()&&lowercase(catalog[p.index].name)==q)return p;
 return {};
}
void GalaxyGateway::reset(const std::vector<Object>& catalog,std::size_t count){
 entries_.clear();maxReach_=0.;
 for(std::size_t i=0;i<std::min(count,catalog.size());++i){
  const auto& o=catalog[i];
  if(o.kind!=Kind::galaxy||o.id=="Milky Way"||!std::isfinite(o.position.length()))continue;
  double radius=galaxyProfile(o).radiusPc;
  entries_.push_back({o.position,radius,i});maxReach_=std::max(maxReach_,radius*galaxyEnterRadius);
 }
 std::sort(entries_.begin(),entries_.end(),[](const auto& a,const auto& b){return a.center.x==b.center.x?a.index<b.index:a.center.x<b.center.x;});
}
std::optional<std::size_t> GalaxyGateway::nearest(Vec position)const{
 if(!std::isfinite(position.length()))return {};
 auto start=std::lower_bound(entries_.begin(),entries_.end(),position.x-maxReach_,[](const auto& a,double x){return a.center.x<x;});
 std::optional<std::size_t> best;double score=galaxyEnterRadius;
 for(auto it=start;it!=entries_.end()&&it->center.x<=position.x+maxReach_;++it){
  double q=(it->center-position).length()/it->radius;
  if(q<score||(q==score&&(!best||it->index<*best))){best=it->index;score=q;}
 }
 return best;
}
std::optional<GalaxyAddress> parseGalaxyAddress(std::string_view text){
 auto delimiter=text.rfind("::");
 if(delimiter==std::string_view::npos||delimiter==0||delimiter+2==text.size())return {};
 auto digits=text.substr(delimiter+2);std::uint64_t n=0;
 auto parsed=std::from_chars(digits.data(),digits.data()+digits.size(),n);
 if(parsed.ec!=std::errc{}||parsed.ptr!=digits.data()+digits.size())return {};
 return GalaxyAddress{std::string(text.substr(0,delimiter)),n};
}
std::string formatGalaxyAddress(std::string_view galaxy,std::uint64_t index){
 return std::string(galaxy)+"::"+std::to_string(index);
}
void GalaxyPopulation::reset(GalaxyProfile profile,std::uint32_t seed,const std::function<double(Vec)>& photo){
 if(!std::isfinite(profile.radiusPc)||profile.radiusPc<=0||!profile.population||profile.population>10000000000000ULL)throw std::range_error("Galaxy profile");
 profile_=profile;seed_=seed;cells_.clear();
 const auto model=deepStructure(seed);
 std::vector<double> weights;std::vector<Vec> centers;double sum=0;
 for(int y=0;y<grid;++y)for(int z=0;z<grid;++z)for(int x=0;x<grid;++x){
  Vec p{(2*x+1-grid)*halfCell,(2*y+1-grid)*halfCell,(2*z+1-grid)*halfCell};
  double w=density(profile.kind,p,model);
  if(photo&&p.length()<extent){double light=photo(p);if(!std::isfinite(light))light=0;light=std::clamp(light,0.,1.);double depth=profile.kind==DeepKind::elliptical?.23:.09;
   w=.02*w+light*std::exp(-std::abs(p.y)/depth);
  }
  centers.push_back(p*profile.radiusPc);weights.push_back(w);sum+=w;
 }
 double cumulative=0;std::uint64_t start=0;
 for(std::size_t i=0;i<weights.size();++i){
  cumulative+=weights[i];auto end=i+1==weights.size()?profile.population:std::min(profile.population,std::uint64_t(cumulative/sum*double(profile.population)));
  end=std::max(start,end);if(end>start)cells_.push_back({centers[i],start,end-start});start=end;
 }
}
Object GalaxyPopulation::makeStar(std::uint64_t id,Vec c,double h)const{
 auto key=hash(id^(std::uint64_t(seed_)<<32));
 Object o;o.kind=Kind::star;o.id="GS-"+std::to_string(seed_)+"-"+std::to_string(id);o.name=o.id;
 o.source="Procedural / synthetic";o.note="Procedural galaxy population (not observed); stable local galaxy ID";
 o.position=c+Vec{2*random(key)-1,2*random(key+1)-1,2*random(key+2)-1}*(h*.98);
 double u=random(key+3);
 o.colorIndex=u<.72?1.4+.5*random(key+4):u<.96?.4+.7*random(key+4):u<.995?-.15+.35*random(key+4):1.1;
 o.luminositySolar=u<.72?.008+.09*random(key+5):u<.96?.25+3*random(key+5):u<.995?5+150*random(key+5):100+2000*random(key+5);
 o.absoluteMagnitude=4.83-2.5*std::log10(o.luminositySolar);return o;
}
Object GalaxyPopulation::star(std::uint64_t id)const{
 if(id>=size())throw std::out_of_range("Galaxy star ID");
 auto it=std::upper_bound(cells_.begin(),cells_.end(),id,[](auto x,const Cell& c){return x<c.begin;});--it;
 Vec center=it->center;double h=halfCell*profile_.radiusPc;auto begin=it->begin,n=it->count;
 while(n>1){h*=.5;for(int i=0;i<8;++i){auto k=childCount(n,i);if(id<begin+k){center=childCenter(center,h,i);n=k;break;}begin+=k;}}
 return makeStar(id,center,h);
}
std::vector<Object> GalaxyPopulation::nearby(Vec observer,std::size_t budget)const{
 if(budget>8192)throw std::range_error("Galaxy local budget");
 struct Node{Vec center;double half,dist;std::uint64_t begin,count;};
 auto cmp=[](const Node& a,const Node& b){return a.dist==b.dist?a.begin>b.begin:a.dist>b.dist;};
 std::priority_queue<Node,std::vector<Node>,decltype(cmp)> queue(cmp);
 auto push=[&](Vec c,double h,std::uint64_t begin,std::uint64_t n){if(n)queue.push({c,h,n==1?(makeStar(begin,c,h).position-observer).length():boxDistance(observer,c,h),begin,n});};
 std::vector<Object> out;out.reserve(budget);
 if(!budget)return out;
 for(auto& c:cells_)push(c.center,halfCell*profile_.radiusPc,c.begin,c.count);
 while(!queue.empty()&&out.size()<budget){
  auto node=queue.top();queue.pop();
  if(node.count==1){out.push_back(makeStar(node.begin,node.center,node.half));continue;}
  auto begin=node.begin;double h=node.half*.5;
  for(int i=0;i<8;++i){auto n=childCount(node.count,i);push(childCenter(node.center,h,i),h,begin,n);begin+=n;}
 }
 return out;
}
}
