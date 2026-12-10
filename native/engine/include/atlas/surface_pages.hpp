#pragma once
#include "atlas/height_tiles.hpp"
#include <algorithm>
#include <array>
namespace ua {
inline constexpr int colorResolution=128,colorSide=130;
inline constexpr std::size_t colorPageBytes=colorSide*colorSide*4;
inline int colorAtlasColumns(int mib){
 return int(std::sqrt(double(std::clamp(mib,8,32))*1024*1024/colorPageBytes));
}
inline Tile parentTile(Tile t){
 if(t.depth<=0)return t;
 auto quadrant=int(t.id&7)-1;
 t.u-=(quadrant&1)*t.size;t.v-=(quadrant>>1)*t.size;t.size*=2;t.id>>=3;--t.depth;return t;
}
inline Tile colorAncestor(Tile t,int maxDepth){while(t.depth>std::max(0,maxDepth))t=parentTile(t);return t;}
// Map local geometry UV to a color ancestor's bordered page in the atlas.
inline std::array<float,4> colorPageTransform(Tile geometry,Tile page,int slot,int columns){
 double atlas=columns*colorSide;
 double x=(slot%columns)*colorSide+1+(geometry.u-page.u)/page.size*colorResolution;
 double y=(slot/columns)*colorSide+1+(geometry.v-page.v)/page.size*colorResolution;
 double scale=geometry.size/page.size*colorResolution/atlas;
 return {float(x/atlas),float(y/atlas),float(scale),float(scale)};
}
}
