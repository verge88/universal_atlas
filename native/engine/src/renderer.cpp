#include "atlas/renderer.hpp"
#include "atlas/solar.hpp"
#include "atlas/minor.hpp"
#include "atlas/additional_visual.hpp"
#include "atlas/universe.hpp"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <limits>
namespace ua {
static Color rgba(unsigned rgb){return {static_cast<unsigned char>(rgb>>16),static_cast<unsigned char>(rgb>>8),static_cast<unsigned char>(rgb),255};}
static bool onscreen(const ScreenPoint& p,int w,int h){return p.x>=0&&p.x<w&&p.y>=0&&p.y<h;}
static Vector2 point(ScreenPoint p){return {float(p.x),float(p.y)};}
Renderer::~Renderer()=default;
void Renderer::catalog(const std::vector<Object>& objects,const SpatialIndex& spatial,const Camera& cam,Mode mode,bool gaia,int filter,int selected,int w,int h,std::size_t budget,bool hideSun,const std::vector<Object>* archive,const std::vector<std::size_t>* archiveIds,int archivePage){
 hits_.clear();auto selection=spatial.select(cam,mode,gaia,filter,w,h,budget);tiles_=selection.tiles;
 if(selected>=0&&std::size_t(selected)<objects.size()&&int(objects[std::size_t(selected)].kind)<=int(Kind::galaxy)&&inLayer(objects[std::size_t(selected)],mode,gaia,filter)&&std::find(selection.indices.begin(),selection.indices.end(),std::size_t(selected))==selection.indices.end()&&budget){if(selection.indices.size()>=budget)selection.indices.pop_back();selection.indices.push_back(std::size_t(selected));}
 // The Sun uses the same emissive photosphere/optics as every other star.
 sunRendered_=false;
 if(hideSun&&budget&&solarContrastActive_){
  // Let the dedicated Solar System renderer own the Sun so background-star
  // dimming and halo suppression never alter the local light source.
  std::erase_if(selection.indices,[&](auto id){return objects[id].id=="Sun";});
 }else if(hideSun&&budget){
  if(sunCatalog_!=&objects){sunCatalog_=&objects;sunIndex_.reset();auto it=std::find_if(objects.begin(),objects.end(),[](const auto& o){return o.id=="Sun";});if(it!=objects.end())sunIndex_=std::size_t(it-objects.begin());}
  if(sunIndex_){if(std::find(selection.indices.begin(),selection.indices.end(),*sunIndex_)==selection.indices.end()){if(selection.indices.size()>=budget)selection.indices.pop_back();selection.indices.push_back(*sunIndex_);}sunRendered_=true;}
 }
 if(archive&&archiveIds&&!archiveIds->empty()&&archivePage>=0&&(filter==0||filter==1)){
  // Do not mix unmatched HYG or Gaia sample stars with the active archival page.
  std::erase_if(selection.indices,[&](auto id){return objects[id].kind==Kind::star&&objects[id].id!="Sun";});
 }
 candidates_=selection.indices.size();hits_.reserve(candidates_);
 // The GPU receives stable high/low coordinates; only selected labels and click picking use CPU projection.
 const double catalogExposure=starExposure_+starBackgroundBias_;
 const bool catalogHalos=starHalos_&&!solarContrastActive_;
 const bool hdr=starHdr_&&stellarHdr_.begin(w,h);
 if(archive&&archiveIds&&archivePage>=0&&(filter==0||filter==1)){
  if(archivePage_!=archivePage){archivePage_=archivePage;archiveStars_.invalidate();}
  // Bound GPU work by the chosen quality budget, while retaining the whole disk page.
  std::vector<std::size_t> drawIds(archiveIds->begin(),archiveIds->begin()+std::min(budget>selection.indices.size()?budget-selection.indices.size():std::size_t(0),archiveIds->size()));
  archiveStars_.draw(*archive,drawIds,cam,w,h,false,hdr,catalogHalos,catalogExposure);candidates_+=drawIds.size();
 }
 stars_.draw(objects,selection.indices,cam,w,h,false,hdr,catalogHalos,catalogExposure);
 if(hdr)stellarHdr_.end(catalogExposure,false);
 pickObjects_=&objects;pickIds_=std::move(selection.indices);pickCamera_=cam;pickWidth_=w;pickHeight_=h;
 if(selected>=0&&std::size_t(selected)<objects.size()&&inLayer(objects[std::size_t(selected)],mode,gaia,filter)){
  const auto& o=objects[std::size_t(selected)];auto p=cam.project(o.position,w,h);
  if(p&&onscreen(*p,w,h)){DrawCircleLines(int(p->x),int(p->y),12,SKYBLUE);DrawText(o.name.c_str(),int(p->x+14*labelScale_),int(p->y-7*labelScale_),int(14*labelScale_),RAYWHITE);}
 }

}
void Renderer::solar(const Camera& cam,double jd,int selected,int w,int h,bool physical,bool world,std::size_t idOffset,bool traced){
 if(!world)clearHits();
 auto pos=[&](Vec p){return world?eclipticToWorld(p):p;};
 if(!traced)for(std::size_t i=0;i<planets.size();++i){
  auto prev=cam.project(pos(orbitPoint(planets[i],jd,0)),w,h);
  for(int s=1;s<=180;++s){
   auto next=cam.project(pos(orbitPoint(planets[i],jd,2*pi*s/180)),w,h);
   if(prev&&next&&onscreen(*prev,w,h)&&onscreen(*next,w,h)){
    Vector2 a=point(*prev),b=point(*next);bool active=selected==int(i)+1;
    DrawLineEx(a,b,active?3.6f:3.0f,Color{1,4,10,205});
    DrawLineEx(a,b,active?1.8f:1.15f,active?Color{105,196,255,235}:Color{82,112,158,205});
   }
   prev=next;
  }
 }
 struct Body{int i;ScreenPoint p;Vec position;double radius,actual,worldRadius,depth;Color col;const char* name;bool projected;};
 std::vector<Body> bodies;
 auto add=[&](int i,Vec bodyPos,double radius,Color col,const char* name){
  Vec pworld=pos(bodyPos),delta=pworld-cam.position;double wr=radius/auKm/(world?pcAu:1);
  double depth=delta.dot(cam.forward()),distance=delta.length();
  if(distance<=wr||depth+wr<=0)return;
  auto p=cam.project(pworld,w,h);
  double actual=wr*h/(2*std::tan(pi/6)*std::max(wr,depth));
  if(actual<2&&(!p||!onscreen(*p,w,h)))return;
  ScreenPoint projected=p.value_or(ScreenPoint{w*.5,h*.5,depth});
  double marker=physical?std::max(.5,actual):std::max(i==0?7.:3.,actual);
  bodies.push_back({i,projected,pworld,marker,actual,wr,depth,col,name,bool(p)});
 };
 add(0,{},695700,Color{255,208,91,255},"Sun");
 for(std::size_t i=0;i<planets.size();++i)add(int(i)+1,solarBodyPosition(int(i)+1,jd),planets[i].radiusKm,rgba(planets[i].rgb),solarBodyName(int(i)+1));
 for(int id=moonId;id<=lastSolarBody;++id)add(id,solarBodyPosition(id,jd),solarBodyRadius(id),id==10?Color{218,194,116,255}:Color{177,176,171,255},solarBodyName(id));
 std::sort(bodies.begin(),bodies.end(),[](auto a,auto b){return a.depth>b.depth;});
 for(auto b:bodies){
  bool detailed=traced||(b.i==0&&sunRendered_)||(b.actual>=2&&globes_.draw(b.i,b.position,b.worldRadius,cam,w,h,jd,world));
  if(!b.projected)continue;
  if(!detailed&&onscreen(b.p,w,h)){
   float rr=float(std::min(b.radius,3000.));
   DrawCircleV(point(b.p),rr+2.2f,Color{0,2,7,235});
   DrawCircleV(point(b.p),rr,b.col);
  }
  if(onscreen(b.p,w,h)){
   if((!traced||b.actual>=2)&&b.radius<250){
    int fs=std::max(11,int(12*labelScale_)),x=int(b.p.x+b.radius+5*labelScale_),y=int(b.p.y);
    int tw=MeasureText(b.name,fs);DrawRectangle(x-3,y-2,tw+6,fs+5,Color{2,7,14,185});
    DrawText(b.name,x+1,y+1,fs,Color{0,0,0,230});DrawText(b.name,x,y,fs,Color{226,236,248,255});
   }
   if(b.i==selected&&b.radius<250){DrawCircleLines(int(b.p.x),int(b.p.y),float(b.radius+6),Color{0,4,10,230});DrawCircleLines(int(b.p.x),int(b.p.y),float(b.radius+4),SKYBLUE);}
   hits_.push_back({idOffset+std::size_t(b.i),b.p.x,b.p.y,std::max(12.,b.radius)});
  }
 }

}
void Renderer::additional(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int selected,int filter,int w,int h){
 std::vector<std::size_t> visible;visible.reserve(ids.size());
 for(auto id:ids){const auto& o=objects[id];if(filter&&filter!=int(o.kind)+1)continue;if(isMinor(o.kind)&&!solarDetail(cam.position))continue;visible.push_back(id);}
 const Vec f=cam.forward();
 std::sort(visible.begin(),visible.end(),[&](auto a,auto b){return (objects[a].position-cam.position).dot(f)>(objects[b].position-cam.position).dot(f);});
 for(auto id:visible){const auto& o=objects[id];bool minor=isMinor(o.kind);
  Color c=o.kind==Kind::nebula?Color{220,116,181,255}:o.kind==Kind::cluster?Color{255,220,150,255}:o.kind==Kind::dwarf?Color{190,170,152,255}:o.kind==Kind::comet?Color{100,220,230,255}:Color{145,139,130,255};
  bool rendered=additionalGpu_.draw(o,cam,w,h,starExposure_,additionalAdapt_);
  auto p=cam.project(o.position,w,h);if(!p||!onscreen(*p,w,h))continue;
  double physical=minor?o.radiusKm/auKm/pcAu:illustrationRadiusPc(o);
  float radius=float(std::clamp(physical*h/(2*std::tan(pi/6)*p->depth),minor?1.5:5.,1200.));
  if(!rendered){if(minor)DrawCircleV(point(*p),std::min(radius,8.f),c);else{DrawCircleLines(int(p->x),int(p->y),5,c);DrawCircleV(point(*p),1,c);}}
  if((int(id)==selected||o.kind==Kind::dwarf||!minor)&&radius<250){DrawText(o.name.c_str(),int(p->x+radius+4),int(p->y),int(12*labelScale_),c);}
  hits_.push_back({id,p->x,p->y,std::max(9.,double(radius))});
 }
}
std::optional<std::size_t> Renderer::pick(float x,float y)const{
 double best=144;std::optional<std::size_t> index;
 if(pickObjects_){for(auto i:pickIds_){auto p=pickCamera_.project((*pickObjects_)[i].position,pickWidth_,pickHeight_);if(!p||!onscreen(*p,pickWidth_,pickHeight_))continue;double d=(p->x-x)*(p->x-x)+(p->y-y)*(p->y-y);if(d<=best){best=d;index=i;}}}
 for(auto h:hits_){double d=(h.x-x)*(h.x-x)+(h.y-y)*(h.y-y);if(d<=h.radius*h.radius&&(d<=best||h.radius>12)){best=d;index=h.index;}}return index;
}
}
