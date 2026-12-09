#include "atlas/terrain.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
namespace ua {
namespace {
constexpr std::array<Vec,6> normals={Vec{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
constexpr std::array<Vec,6> axesU={Vec{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
constexpr std::array<Vec,6> axesV={Vec{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};
double surfaceRadius(Vec d,double r,unsigned seed,bool ocean=false,const ElevationGrid* dem=nullptr){double h=dem?dem->sample(d)/r:terrainHeight(d,seed);return r*(1+(ocean?std::max(0.,h):h));}
Vec normalAt(Vec d,unsigned seed,double radius,const ElevationGrid* dem){
 Vec a=(std::abs(d.y)<.9?Vec{0,1,0}:Vec{1,0,0}).cross(d).unit(),b=d.cross(a);
 constexpr double eps=2e-6;
 auto diff=[&](Vec t){Vec a=(d+t*eps).unit(),b=(d-t*eps).unit();return a*(surfaceRadius(a,radius,seed,false,dem)/radius)-b*(surfaceRadius(b,radius,seed,false,dem)/radius);};
 return diff(a).cross(diff(b)).unit();
}
}
Vec cubeDirection(int face,double u,double v){if(face<0||face>5)throw std::range_error("Cube face");return (normals[face]+axesU[face]*u+axesV[face]*v).unit();}
std::vector<Tile> terrainTiles(Vec observer,std::size_t budget,double threshold,int maxDepth,unsigned seed,bool ocean,const ElevationGrid* dem,double radiusM){
 budget=std::clamp<std::size_t>(budget,6,240);maxDepth=std::clamp(maxDepth,0,19);
 std::vector<Tile> tiles;for(int f=0;f<6;++f)tiles.push_back({f,0,-1,-1,2,std::uint64_t(f+1)});
 while(tiles.size()+3<=budget){
  std::size_t best=tiles.size();double score=threshold;
  for(std::size_t i=0;i<tiles.size();++i){auto t=tiles[i];if(t.depth>=maxDepth)continue;
   Vec center=cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5);
   center=center*(surfaceRadius(center,radiusM,seed,ocean,dem)/radiusM);double s=t.size/std::max(1e-8,(center-observer).length());
   if(s>score){best=i;score=s;}
  }
  if(best==tiles.size())break;
  Tile p=tiles[best];tiles.erase(tiles.begin()+best);double half=p.size*.5;
  for(int j=0;j<4;++j)tiles.push_back({p.face,p.depth+1,p.u+(j&1)*half,p.v+(j>>1)*half,half,(p.id<<3)|std::uint64_t(j+1)});
 }
 return tiles;
}
SurfaceMesh buildPatch(const Tile& t,double radiusM,unsigned seed,int n,bool ocean,const ElevationGrid* dem){
 if(n<2||n>64||!(radiusM>0))throw std::range_error("Invalid terrain patch");
 SurfaceMesh m;
 Vec center=cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5);m.origin=center*surfaceRadius(center,radiusM,seed,ocean,dem);
 auto add=[&](int x,int y,double drop){
  Vec d=cubeDirection(t.face,t.u+t.size*x/n,t.v+t.size*y/n),p=d*(surfaceRadius(d,radiusM,seed,ocean,dem)-drop)-m.origin;
  double h=dem?dem->sample(d)/radiusM:terrainHeight(d,seed);bool water=ocean&&h<0;Vec normal=water?d:normalAt(d,seed,radiusM,dem);
  std::array<int,3> c=h<-.001?std::array<int,3>{48,91,130}:h>.002?std::array<int,3>{208,215,223}:std::array<int,3>{102,140,83};
  for(double a:{p.x,p.y,p.z})m.positions.push_back(float(a));
  for(double a:{normal.x,normal.y,normal.z})m.normals.push_back(float(a));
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
Vec SurfaceCamera::radial()const{return position.length()>0?position.unit():Vec{1,0,0};}
Vec SurfaceCamera::north()const{Vec n=Vec{0,1,0}-radial()*radial().y;if(n.length()<1e-7)n=Vec{0,0,1}-radial()*radial().z;return n.unit();}
Vec SurfaceCamera::forward()const{Vec n=north(),e=n.cross(radial()).unit();return (n*std::cos(yaw)+e*std::sin(yaw))*std::cos(pitch)+radial()*std::sin(pitch);}
Vec SurfaceCamera::viewUp()const{Vec n=north(),e=n.cross(radial()).unit();Vec h=n*std::cos(yaw)+e*std::sin(yaw);return radial()*std::cos(pitch)-h*std::sin(pitch);}
void SurfaceCamera::reset(double r,unsigned s){if(!(r>0))throw std::range_error("Planet radius");radiusM=r;seed=s;position=Vec{.7,.4,.6}.unit()*(r*3);yaw=0;pitch=-pi/2+.03;descending=false;}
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
 if(a<=2.00001){descending=false;pitch=-.18;}
}
}
