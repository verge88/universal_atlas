#pragma once
#include "atlas/height_tiles.hpp"
#include <algorithm>
#include <array>
namespace ua {
inline constexpr int colorResolution=128,colorSide=130;
inline int exoColorDepth(int quality){return quality<=0?6:quality==1?8:9;}
inline int exoFaceResolution(int quality){return colorResolution*(1<<exoColorDepth(quality));}
inline constexpr std::size_t colorPageBytes=colorSide*colorSide*4;
inline int colorAtlasColumns(int mib,bool paired=false){
 return int(std::sqrt(double(std::clamp(mib,8,32))*1024*1024/(colorPageBytes*(paired?2:1))));
}
inline Tile parentTile(Tile t){
 if(t.depth<=0)return t;
 auto quadrant=int(t.id&7)-1;
 t.u-=(quadrant&1)*t.size;t.v-=(quadrant>>1)*t.size;t.size*=2;t.id>>=3;--t.depth;return t;
}
inline Tile colorAncestor(Tile t,int maxDepth){while(t.depth>std::max(0,maxDepth))t=parentTile(t);return t;}
// Inverse of cubeDirection, matching build_surface_pages.py face ordering.
struct ColorCubeUV {int face;double u,v;};
inline ColorCubeUV colorCubeUV(Vec p){
 double x=std::abs(p.x),y=std::abs(p.y),z=std::abs(p.z);
 if(x>=y&&x>=z&&x>0.)return p.x>=0?ColorCubeUV{0,-p.z/x,p.y/x}:ColorCubeUV{1,p.z/x,p.y/x};
 if(y>=z&&y>0.)return p.y>=0?ColorCubeUV{2,p.x/y,-p.z/y}:ColorCubeUV{3,p.x/y,p.z/y};
 if(z>0.)return p.z>=0?ColorCubeUV{4,p.x/z,p.y/z}:ColorCubeUV{5,-p.x/z,p.y/z};
 return {0,0.,0.};
}
// Sparse table for model pages: 4096 slots, two RGBA8 texels per slot.
inline constexpr unsigned sparseColorSlots=4096,sparseColorWidth=256,sparseColorHeight=32,sparseColorProbes=32;
inline unsigned sparseColorHash(std::uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return (x^(x>>16))&(sparseColorSlots-1);}
inline std::uint32_t sparseColorKey(const unsigned char* p){return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
inline bool sparseColorInsert(std::vector<unsigned char>& table,Tile t,int slot,int columns){
 if(t.depth<0||t.depth>9||t.id>0xffffffffULL||!t.id||table.size()!=sparseColorSlots*8)return false;
 auto key=std::uint32_t(t.id);unsigned start=sparseColorHash(key);
 for(unsigned i=0;i<sparseColorProbes;++i){auto p=table.data()+8*((start+i)&(sparseColorSlots-1));auto old=sparseColorKey(p);
  if(old&&old!=key)continue;
  for(int b=0;b<4;++b)p[b]=static_cast<unsigned char>(key>>(8*b));
  p[4]=static_cast<unsigned char>(slot%columns);p[5]=static_cast<unsigned char>(slot/columns);p[6]=static_cast<unsigned char>(t.depth);p[7]=255;return true;
 }return false;
}
inline std::optional<std::array<unsigned char,4>> sparseColorLookup(const std::vector<unsigned char>& table,Tile t){
 if(table.size()!=sparseColorSlots*8)return {};
 for(;;){auto key=std::uint32_t(t.id);unsigned start=sparseColorHash(key);
  for(unsigned i=0;i<sparseColorProbes;++i){auto p=table.data()+8*((start+i)&(sparseColorSlots-1));auto old=sparseColorKey(p);
   if(!old)break;if(old==key)return std::array<unsigned char,4>{p[4],p[5],p[6],p[7]};}
  if(!t.depth)break;t=parentTile(t);
 }return {};
}
inline int colorPageTableRow(int face,int depth,int y,int maxDepth){
 return face*((2<<maxDepth)-1)+(1<<depth)-1+y;
}
// Select visible quadtree leaves by projected texel footprint, not terrain
// height. The nearest point bound helps when the disk overflows the viewport.
inline std::vector<Tile> orbitalColorTiles(Vec observer,double focal,std::size_t budget,int maxDepth){
 budget=std::clamp<std::size_t>(budget,6,240);maxDepth=std::clamp(maxDepth,0,9);
 std::vector<Tile> result;
 for(int face=0;face<6;++face)result.push_back({face,0,-1.,-1.,2.,std::uint64_t(face+1)});
 double distance=observer.length();Vec direction=observer.unit();
 while(result.size()+3<=budget){
  std::size_t best=result.size();double score=1.;
  for(std::size_t i=0;i<result.size();++i){
   const auto& t=result[i];if(t.depth>=maxDepth)continue;
   Vec center=cubeDirection(t.face,t.u+t.size*.5,t.v+t.size*.5);
   double extent=std::min(2.,t.size*.8);
   if(center.dot(direction)+extent<1./std::max(1.,distance))continue;
   double near=std::max({.0001,distance-1.,(center-observer).length()-extent});
   double s=focal*t.size/(near*colorResolution);
   if(s>score){score=s;best=i;}
  }
  if(best==result.size())break;
  Tile parent=result[best];result.erase(result.begin()+best);
  for(auto child:tileChildren(parent))result.push_back(child);
 }
 return result;
}
// Map local geometry UV to a color ancestor's bordered page in the atlas.
inline std::array<float,4> colorPageTransform(Tile geometry,Tile page,int slot,int columns,bool paired=false){
 double atlas=columns*colorSide;
 double x=(slot%columns)*colorSide+1+(geometry.u-page.u)/page.size*colorResolution;
 double y=(slot/columns)*colorSide+1+(geometry.v-page.v)/page.size*colorResolution;
 double scale=geometry.size/page.size*colorResolution/atlas;
 return {float(x/atlas),float(y/atlas/(paired?2.:1.)),float(scale),float(scale/(paired?2.:1.))};
}
}
