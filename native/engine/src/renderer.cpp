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
Renderer::~Renderer(){if(terrainReady_){UnloadMesh(planetMesh_);UnloadMaterial(planetMaterial_);}}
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
void Renderer::rebuildTerrain(unsigned seed){
 if(terrainReady_){UnloadMesh(planetMesh_);UnloadMaterial(planetMaterial_);terrainReady_=false;}
 constexpr int n=48,side=n+1,vcount=6*side*side,tcount=6*n*n*2;
 Mesh m{};m.vertexCount=vcount;m.triangleCount=tcount;
 m.vertices=static_cast<float*>(MemAlloc(vcount*3*sizeof(float)));
 m.normals=static_cast<float*>(MemAlloc(vcount*3*sizeof(float)));
 m.colors=static_cast<unsigned char*>(MemAlloc(vcount*4));
 m.indices=static_cast<unsigned short*>(MemAlloc(tcount*3*sizeof(unsigned short)));
 const std::array<Vec,6> normal={Vec{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
 const std::array<Vec,6> u={Vec{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
 const std::array<Vec,6> v={Vec{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};
 int vi=0,ii=0;
 for(int f=0;f<6;++f){
  for(int y=0;y<=n;++y)for(int x=0;x<=n;++x){
   Vec d=(normal[f]+u[f]*(2.*x/n-1)+v[f]*(2.*y/n-1)).unit(),p=terrainPoint(d,seed);
   double h=terrainHeight(d,seed),light=.2+.8*std::max(0.,d.dot(Vec{.7,.4,.6}.unit()));
   Color c=h<-.001?Color{23,75,126,255}:h>.002?Color{211,217,225,255}:Color{91,135,72,255};
   m.vertices[3*vi]=float(p.x);m.vertices[3*vi+1]=float(p.y);m.vertices[3*vi+2]=float(p.z);
   m.normals[3*vi]=float(d.x);m.normals[3*vi+1]=float(d.y);m.normals[3*vi+2]=float(d.z);
   m.colors[4*vi]=static_cast<unsigned char>(c.r*light);m.colors[4*vi+1]=static_cast<unsigned char>(c.g*light);m.colors[4*vi+2]=static_cast<unsigned char>(c.b*light);m.colors[4*vi+3]=255;++vi;
  }
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){int a=f*side*side+y*side+x;for(int j:{a,a+1,a+side,a+1,a+side+1,a+side})m.indices[ii++]=static_cast<unsigned short>(j);}
 }
 UploadMesh(&m,false);planetMesh_=m;planetMaterial_=LoadMaterialDefault();terrainReady_=true;
}
void Renderer::terrain(double yaw,double pitch,double distance){
 if(!terrainReady_)return;
 Camera3D c{};c.position={float(distance*std::cos(pitch)*std::cos(yaw)),float(distance*std::sin(pitch)),float(distance*std::cos(pitch)*std::sin(yaw))};c.target={0,0,0};c.up={0,1,0};c.fovy=50;c.projection=CAMERA_PERSPECTIVE;
 BeginMode3D(c);DrawMesh(planetMesh_,planetMaterial_,MatrixIdentity());EndMode3D();
}
}
