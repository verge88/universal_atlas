#include "atlas/renderer.hpp"
#include "atlas/solar.hpp"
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
void Renderer::catalog(const std::vector<Object>& objects,const SpatialIndex& spatial,const Camera& cam,Mode mode,bool gaia,int filter,int selected,int w,int h,std::size_t budget,bool hideSun){
 hits_.clear();auto selection=spatial.select(cam,mode,gaia,filter,w,h,budget);tiles_=selection.tiles;
 if(selected>=0&&std::size_t(selected)<objects.size()&&inLayer(objects[std::size_t(selected)],mode,gaia,filter)&&std::find(selection.indices.begin(),selection.indices.end(),std::size_t(selected))==selection.indices.end()&&budget){if(selection.indices.size()>=budget)selection.indices.pop_back();selection.indices.push_back(std::size_t(selected));}
 if(hideSun)std::erase_if(selection.indices,[&](auto id){return objects[id].id=="Sun";});
 candidates_=selection.indices.size();hits_.reserve(candidates_);
 // The GPU receives stable high/low coordinates; only selected labels and click picking use CPU projection.
 stars_.draw(objects,selection.indices,cam,w,h);
 pickObjects_=&objects;pickIds_=std::move(selection.indices);pickCamera_=cam;pickWidth_=w;pickHeight_=h;
 if(selected>=0&&std::size_t(selected)<objects.size()&&inLayer(objects[std::size_t(selected)],mode,gaia,filter)){
  const auto& o=objects[std::size_t(selected)];auto p=cam.project(o.position,w,h);
  if(p&&onscreen(*p,w,h)){DrawCircleLines(int(p->x),int(p->y),12,SKYBLUE);DrawText(o.name.c_str(),int(p->x)+14,int(p->y)-7,14,RAYWHITE);}
 }

}
void Renderer::solar(const Camera& cam,double jd,int selected,int w,int h,bool physical,bool world,std::size_t idOffset){
 if(!world)clearHits();
 auto pos=[&](Vec p){return world?eclipticToWorld(p):p;};
 for(std::size_t i=0;i<planets.size();++i){
  auto prev=cam.project(pos(orbitPoint(planets[i],jd,0)),w,h);
  for(int s=1;s<=180;++s){
   auto next=cam.project(pos(orbitPoint(planets[i],jd,2*pi*s/180)),w,h);
   if(prev&&next&&onscreen(*prev,w,h)&&onscreen(*next,w,h))DrawLineV(point(*prev),point(*next),Color{60,76,108,255});
   prev=next;
  }
 }
 struct Body{int i;ScreenPoint p;double radius;Color col;const char* name;};
 std::vector<Body> bodies;
 auto add=[&](int i,Vec bodyPos,double radius,Color col,const char* name){
  auto p=cam.project(pos(bodyPos),w,h);if(!p||!onscreen(*p,w,h))return;
  double r=radius/auKm/(world?pcAu:1)*h/(2*std::tan(pi/6)*p->depth);
  bodies.push_back({i,*p,physical?std::clamp(r,.5,2000.):std::clamp(r, i==0?7.:3.,25.),col,name});
 };
 add(0,{},695700,Color{255,208,91,255},"Sun");
 for(std::size_t i=0;i<planets.size();++i)add(int(i)+1,planetPosition(planets[i],jd),planets[i].radiusKm,rgba(planets[i].rgb),planets[i].name);
 std::sort(bodies.begin(),bodies.end(),[](auto a,auto b){return a.p.depth>b.p.depth;});
 for(auto b:bodies){DrawCircleV(point(b.p),float(b.radius),b.col);DrawText(b.name,int(b.p.x+b.radius+4),int(b.p.y),12,LIGHTGRAY);if(b.i==selected)DrawCircleLines(int(b.p.x),int(b.p.y),float(b.radius+5),SKYBLUE);hits_.push_back({idOffset+std::size_t(b.i),b.p.x,b.p.y});}
}
std::optional<std::size_t> Renderer::pick(float x,float y)const{
 double best=144;std::optional<std::size_t> index;
 if(pickObjects_){for(auto i:pickIds_){auto p=pickCamera_.project((*pickObjects_)[i].position,pickWidth_,pickHeight_);if(!p||!onscreen(*p,pickWidth_,pickHeight_))continue;double d=(p->x-x)*(p->x-x)+(p->y-y)*(p->y-y);if(d<=best){best=d;index=i;}}}
 for(auto h:hits_){double d=(h.x-x)*(h.x-x)+(h.y-y)*(h.y-y);if(d<=best){best=d;index=h.index;}}return index;
}
}
