#include "atlas/terrain.hpp"
#include "atlas/height_tiles.hpp"
#include <unordered_set>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <queue>
namespace ua {
namespace {
constexpr std::array<Vec,6> normals={Vec{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
constexpr std::array<Vec,6> axesU={Vec{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
constexpr std::array<Vec,6> axesV={Vec{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};
double waterDepth(Vec d,double bed,bool ocean,const ElevationGrid* dem){return ocean?std::max({0.,-bed,dem?dem->waterDepth(d,bed):0.}):0.;}
double surfaceRadius(Vec d,double r,unsigned seed,bool ocean=false,const ElevationGrid* dem=nullptr){double h=dem?dem->sample(d):terrainHeight(d,seed)*r;return r+h+waterDepth(d,h,ocean,dem);}
Vec normalAt(Vec d,unsigned seed,double radius,const ElevationGrid* dem){
 Vec a=(std::abs(d.y)<.9?Vec{0,1,0}:Vec{1,0,0}).cross(d).unit(),b=d.cross(a);
 constexpr double eps=2e-6;
 auto diff=[&](Vec t){Vec a=(d+t*eps).unit(),b=(d-t*eps).unit();return a*(surfaceRadius(a,radius,seed,false,dem)/radius)-b*(surfaceRadius(b,radius,seed,false,dem)/radius);};
 return diff(a).cross(diff(b)).unit();
}
}
Vec cubeDirection(int face,double u,double v){if(face<0||face>5)throw std::range_error("Cube face");return (normals[face]+axesU[face]*u+axesV[face]*v).unit();}
std::vector<Tile> terrainTiles(Vec observer,std::size_t budget,double threshold,int maxDepth,unsigned seed,bool ocean,const ElevationGrid* dem,double radiusM){
 budget=std::clamp<std::size_t>(budget,6,360);maxDepth=std::clamp(maxDepth,0,20);
 struct Candidate {double score;std::size_t index;bool operator<(const Candidate& other)const{return score==other.score?index>other.index:score<other.score;}};
 std::priority_queue<Candidate> queue;
 std::vector<Tile> nodes;std::vector<bool> live;nodes.reserve(480);live.reserve(480);
 auto add=[&](Tile tile){std::size_t i=nodes.size();nodes.push_back(tile);live.push_back(true);
  if(tile.depth<maxDepth){Vec center=cubeDirection(tile.face,tile.u+tile.size*.5,tile.v+tile.size*.5);
   center=center*(surfaceRadius(center,radiusM,seed,ocean,dem)/radiusM);double score=tile.size/std::max(1e-8,(center-observer).length());
   if(score>threshold)queue.push({score,i});
  }};
 for(int f=0;f<6;++f)add({f,0,-1,-1,2,std::uint64_t(f+1)});
 std::size_t count=6;
 while(count+3<=budget&&!queue.empty()){
  auto best=queue.top();queue.pop();live[best.index]=false;Tile parent=nodes[best.index];double half=parent.size*.5;
  for(int j=0;j<4;++j)add({parent.face,parent.depth+1,parent.u+(j&1)*half,parent.v+(j>>1)*half,half,(parent.id<<3)|std::uint64_t(j+1)});
  count+=3;
 }
 std::vector<Tile> tiles;tiles.reserve(count);for(std::size_t i=0;i<nodes.size();++i)if(live[i])tiles.push_back(nodes[i]);
 return tiles;
}
SurfaceMesh buildPatch(const Tile& t,double radiusM,unsigned seed,int n,bool ocean,const ElevationGrid* dem){
 if(n<2||n>64||!(radiusM>0))throw std::range_error("Invalid terrain patch");
 SurfaceMesh m;
 Vec center=cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5);m.origin=center*surfaceRadius(center,radiusM,seed,ocean,dem);
 auto add=[&](int x,int y,double drop){
  Vec d=cubeDirection(t.face,t.u+t.size*x/n,t.v+t.size*y/n),p=d*(surfaceRadius(d,radiusM,seed,ocean,dem)-drop)-m.origin;
  double h=dem?dem->sample(d)/radiusM:terrainHeight(d,seed);double depth=waterDepth(d,h*radiusM,ocean,dem);bool water=depth>0.;Vec normal=water?d:normalAt(d,seed,radiusM,dem);
  std::array<int,3> c=h<-.001?std::array<int,3>{48,91,130}:h>.002?std::array<int,3>{208,215,223}:std::array<int,3>{102,140,83};
  for(double a:{p.x,p.y,p.z})m.positions.push_back(float(a));
  for(double a:{normal.x,normal.y,normal.z})m.normals.push_back(float(a));
  m.texcoords.push_back(float(x)/n);m.texcoords.push_back(float(y)/n);
  if(water)c[0]=int(std::lround(255*std::clamp(std::log1p(depth)/std::log(10001.),0.,1.)));
  for(int a:c)m.colors.push_back(static_cast<unsigned char>(a));m.colors.push_back(water?0:255);
 };
 const int stride=n+1;
 for(int y=0;y<=n;++y)for(int x=0;x<=n;++x)add(x,y,0);
 auto index=[&](int a){m.indices.push_back(static_cast<unsigned short>(a));};
 for(int y=0;y<n;++y)for(int x=0;x<n;++x){int a=y*stride+x;for(int j:{a,a+1,a+stride,a+1,a+stride+1,a+stride})index(j);}
 // Duplicate edge vertices as inward radial skirts to cover unequal neighboring LODs.
 std::vector<std::array<int,2>> edge;
 for(int x=0;x<n;++x)edge.push_back({x,0});
 for(int y=0;y<n;++y)edge.push_back({n,y});
 for(int x=n;x>0;--x)edge.push_back({x,n});
 for(int y=n;y>0;--y)edge.push_back({0,y});
 const int base=stride*stride;
 for(auto e:edge)add(e[0],e[1],std::max(.02,radiusM*t.size*.025));
 for(int i=0;i<int(edge.size());++i){int j=(i+1)%int(edge.size()),a=edge[i][1]*stride+edge[i][0],b=edge[j][1]*stride+edge[j][0];for(int k:{a,base+i,b,b,base+i,base+j})index(k);}
 return m;
}
HeightTile buildHeightTile(const Tile& t,double radius,unsigned seed,bool ocean,const ElevationGrid* dem){
 if(t.face<0||t.face>5||!std::isfinite(radius)||radius<=0||!std::isfinite(t.size)||t.size<=0)throw std::range_error("Invalid height tile");
 HeightTile h;h.tile=t;h.radius=radius;h.ocean=ocean;h.axisU=axesU[t.face];h.axisV=axesV[t.face];
 h.cubeCenter=normals[t.face]+h.axisU*(t.u+t.size*.5)+h.axisV*(t.v+t.size*.5);
 Vec d=h.cubeCenter.unit();
 auto sample=[&](Vec p){return dem?dem->sample(p):terrainHeight(p,seed)*radius;};
 h.centerHeight=sample(d);h.centerWater=waterDepth(d,h.centerHeight,ocean,dem);h.centerRadius=radius+h.centerHeight+h.centerWater;h.origin=d*h.centerRadius;
 // Border samples use the same cube face extension: continuous across seams.
 h.heights.reserve(heightSide*heightSide);h.waterDepths.reserve(heightSide*heightSide);
 for(int y=-1;y<=heightResolution+1;++y)for(int x=-1;x<=heightResolution+1;++x){
  Vec p=cubeDirection(t.face,t.u+t.size*x/heightResolution,t.v+t.size*y/heightResolution);
  double bed=sample(p);h.heights.push_back(float(bed-h.centerHeight));h.waterDepths.push_back(float(waterDepth(p,bed,ocean,dem)));
 }
 return h;
}
Vec heightTilePosition(const HeightTile& t,int x,int y,bool skirt){
 if(x<0||x>heightResolution||y<0||y>heightResolution)throw std::range_error("Height coordinate");
 Vec delta=(t.axisU*(double(x)/heightResolution-.5)+t.axisV*(double(y)/heightResolution-.5))*t.tile.size;
 double a=t.cubeCenter.length(),b=(t.cubeCenter+delta).length();
 double difference=(2*t.cubeCenter.dot(delta)+delta.dot(delta))/(a+b);
 Vec direction=t.cubeCenter/a;
 Vec dd=delta/b-t.cubeCenter*(difference/(a*b));Vec n=direction+dd;
 // Raw heights are retained for water classification; compare with center radius.
 double raw=t.centerHeight+t.heights[std::size_t(y+1)*heightSide+x+1];
 double depth=t.waterDepths.empty()?(t.ocean?std::max(0.,-raw):0.):t.waterDepths[std::size_t(y+1)*heightSide+x+1];
 double localRadius=t.radius+raw+depth;
 return dd*t.centerRadius+n*(localRadius-t.centerRadius-(skirt?std::max(.02,t.radius*t.tile.size*.025):0.));
}
TerrainGrid sharedTerrainGrid(){
 TerrainGrid g;constexpr int n=heightResolution,stride=n+1;
 auto add=[&](int x,int y,bool skirt){g.vertices.insert(g.vertices.end(),{float(x),float(y),skirt?1.f:0.f});};
 auto index=[&](int i){g.indices.push_back(static_cast<unsigned short>(i));};
 for(int y=0;y<=n;++y)for(int x=0;x<=n;++x)add(x,y,false);
 for(int y=0;y<n;++y)for(int x=0;x<n;++x){int a=y*stride+x;for(int j:{a,a+1,a+stride,a+1,a+stride+1,a+stride})index(j);}
 std::vector<std::array<int,2>> edge;
 for(int x=0;x<n;++x)edge.push_back({x,0});
 for(int y=0;y<n;++y)edge.push_back({n,y});
 for(int x=n;x>0;--x)edge.push_back({x,n});
 for(int y=n;y>0;--y)edge.push_back({0,y});
 int base=stride*stride;for(auto e:edge)add(e[0],e[1],true);
 for(int i=0;i<int(edge.size());++i){int j=(i+1)%int(edge.size()),a=edge[i][1]*stride+edge[i][0],b=edge[j][1]*stride+edge[j][0];for(int k:{a,base+i,b,b,base+i,base+j})index(k);}
 return g;
}
std::array<Tile,4> tileChildren(const Tile& t){
 std::array<Tile,4> a{};double half=t.size*.5;
 for(int j=0;j<4;++j)a[j]={t.face,t.depth+1,t.u+(j&1)*half,t.v+(j>>1)*half,half,(t.id<<3)|std::uint64_t(j+1)};
 return a;
}
std::vector<Tile> tileHierarchy(const std::vector<Tile>& leaves){
 std::unordered_set<std::uint64_t> split;
 for(auto t:leaves)for(int d=t.depth;d>0;--d){t.id>>=3;split.insert(t.id);}
 std::vector<Tile> all;
 for(int f=0;f<6;++f)all.push_back({f,0,-1,-1,2,std::uint64_t(f+1)});
 for(std::size_t i=0;i<all.size();++i)if(split.contains(all[i].id)){auto a=tileChildren(all[i]);all.insert(all.end(),a.begin(),a.end());}
 return all;
}
std::vector<Tile> readyTerrainFrontier(const std::vector<Tile>& wanted,const std::function<bool(std::uint64_t)>& ready){
 std::unordered_set<std::uint64_t> split;
 for(auto t:wanted)for(int d=t.depth;d>0;--d){t.id>>=3;split.insert(t.id);}
 std::vector<Tile> result;
 std::function<void(Tile)> visit=[&](Tile t){
  if(split.contains(t.id)){auto children=tileChildren(t);
   if(std::all_of(children.begin(),children.end(),[&](Tile c){return ready(c.id);})){for(auto c:children)visit(c);return;}
  }if(ready(t.id))result.push_back(t);
 };
 for(int f=0;f<6;++f)visit({f,0,-1,-1,2,std::uint64_t(f+1)});
 return result;
}
Vec SurfaceCamera::radial()const{return position.length()>0?position.unit():Vec{1,0,0};}
Vec SurfaceCamera::north()const{Vec n=Vec{0,1,0}-radial()*radial().y;if(n.length()<1e-7)n=Vec{0,0,1}-radial()*radial().z;return n.unit();}
Vec SurfaceCamera::forward()const{if(renderForward)return *renderForward;Vec n=north(),e=n.cross(radial()).unit();return (n*std::cos(yaw)+e*std::sin(yaw))*std::cos(pitch)+radial()*std::sin(pitch);}
Vec SurfaceCamera::viewUp()const{if(renderUp)return *renderUp;Vec n=north(),e=n.cross(radial()).unit();Vec h=n*std::cos(yaw)+e*std::sin(yaw);Vec u=radial()*std::cos(pitch)-h*std::sin(pitch);return u*std::cos(roll)+forward().cross(u).unit()*std::sin(roll);}
void SurfaceCamera::alignUp(Vec desired){roll=0;Vec f=forward(),p=desired-f*desired.dot(f);if(p.length()>1e-8)roll=std::atan2(p.dot(f.cross(viewUp()).unit()),p.dot(viewUp()));}
void SurfaceCamera::reset(double r,unsigned s){if(!(r>0))throw std::range_error("Planet radius");renderForward.reset();renderUp.reset();radiusM=r;seed=s;position=Vec{.7,.4,.6}.unit()*(r*3);yaw=0;pitch=-pi/2+.03;roll=0;descending=false;}
double SurfaceCamera::groundRadius()const{return surfaceRadius(radial(),radiusM,seed,ocean,dem.get());}
double SurfaceCamera::altitude()const{return position.length()-groundRadius();}
void SurfaceCamera::clampGround(){Vec d=radial();double floor=surfaceRadius(d,radiusM,seed,ocean,dem.get())+2.;if(position.length()<floor)position=d*floor;}
void SurfaceCamera::turn(double dx,double dy){yaw=std::remainder(yaw-dx*.003,2*pi);pitch=std::clamp(pitch-dy*.003,-pi/2+.003,pi/2-.003);}
void SurfaceCamera::move(double f,double r,double vertical,double dt,bool boost){
 if(!f&&!r&&!vertical)return;descending=false;
 Vec n=north(),e=n.cross(radial()).unit(),h=n*std::cos(yaw)+e*std::sin(yaw),right=h.cross(radial()).unit();
 Vec d=h*f+right*r+radial()*vertical;
 double speed=std::clamp(std::max(0.,altitude())*.4,4.,radiusM*.3)*(boost?5.:1.);
 position=position+d.unit()*speed*std::clamp(dt,0.,.1);clampGround();
}
void SurfaceCamera::zoom(double wheel){if(!wheel)return;descending=false;Vec d=radial();double a=std::clamp(std::max(2.,altitude())*std::exp(-wheel*.3),2.,radiusM*7.);position=d*(surfaceRadius(d,radiusM,seed,ocean,dem.get())+a);clampGround();}
void SurfaceCamera::update(double dt){
 if(!descending){clampGround();return;}
 Vec d=radial();double a=std::max(2.,altitude()),step=std::max(8.,a*1.6)*std::clamp(dt,0.,.1);
 a=std::max(2.,a-step);position=d*(surfaceRadius(d,radiusM,seed,ocean,dem.get())+a);
 if(a<=2.00001){descending=false;pitch=-.12;roll=0;}
}
}
