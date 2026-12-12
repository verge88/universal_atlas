#include "atlas/height_tiles.hpp"
#include "atlas/surface_pages.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 constexpr double radius=6371000.;
 auto roots=terrainTiles({0,0,30},6);
 auto grid=sharedTerrainGrid();
 check(grid.vertices.size()==3*(33*33+128)&&grid.indices.size()==6*(32*32+128),"shared mesh topology");
 for(auto i:grid.indices)check(i<grid.vertices.size()/3,"index range");
 ElevationGrid dem(4,2,{100,200,-300,400,100,200,-300,400});
 for(bool ocean:{false,true}){
  Tile t=roots[0];for(int i=0;i<19;++i)t=tileChildren(t)[i%4];
  for(auto tile:{roots[0],t}){
   auto p=buildHeightTile(tile,radius,42,ocean,&dem);check(p.heights.size()==heightSide*heightSide,"height border");
   auto ref=buildPatch(tile,radius,42,heightResolution,ocean,&dem);
   for(int y:{0,16,32})for(int x:{0,16,32}){
    auto d=cubeDirection(tile.face,tile.u+tile.size*x/32.,tile.v+tile.size*y/32.);double h=dem.sample(d);
    Vec expected=d*(radius+(ocean?std::max(0.,h):h));
    Vec actual=p.origin+heightTilePosition(p,x,y);
    check((actual-expected).length()<.002,"stable reconstruction");
    int i=(y*33+x)*3;
    Vec mesh=ref.origin+Vec{ref.positions[i],ref.positions[i+1],ref.positions[i+2]};
    check((actual-mesh).length()<1.,"CPU reference agreement");
   }
  }
 }
 // An inland lake is above the global sea level. Both terrain pipelines and
 // collision must use its actual surface, not clamp only negative elevations.
 ElevationGrid inland([](Vec){return 1200.;},[](Vec,double){return 80.;});
 for(bool enabled:{false,true}){
  auto tile=buildHeightTile(roots[0],radius,42,enabled,&inland);
  auto mesh=buildPatch(roots[0],radius,42,heightResolution,enabled,&inland);
  auto d=cubeDirection(roots[0].face,-1,-1);
  double level=radius+1200.+(enabled?80.:0.);
  check(std::abs(tile.centerWater-(enabled?80.:0.))<1e-8,"inland water height channel");
  check((tile.origin+heightTilePosition(tile,0,0)-d*level).length()<.002,"inland GPU reconstruction");
  check((mesh.origin+Vec{mesh.positions[0],mesh.positions[1],mesh.positions[2]}-d*level).length()<1.,"inland CPU reconstruction");
  check(mesh.colors[3]==(enabled?0:255),"inland water material");
  SurfaceCamera camera;camera.reset(radius,42);camera.dem=std::make_shared<const ElevationGrid>(inland);camera.ocean=enabled;camera.position=d*radius;camera.clampGround();
  check(std::abs(camera.position.length()-level-2.)<.001,"inland lake collision");
 }
 for(int face=0;face<6;++face)for(double u:{-.8,0.,.8})for(double v:{-.7,0.,.7}){
  auto q=colorCubeUV(cubeDirection(face,u,v));
  check(q.face==face&&std::abs(q.u-u)<1e-12&&std::abs(q.v-v)<1e-12,"inverse cube map orientation");
 }
 check(colorPageTableRow(5,7,127,7)==1529,"page table last row");
 auto far=orbitalColorTiles({0,0,10.},800.,96,7),close=orbitalColorTiles({0,0,1.001},800.,96,7);
 int farDepth=0,closeDepth=0;double area=0.;
 for(auto t:far)farDepth=std::max(farDepth,t.depth);
 for(auto t:close){closeDepth=std::max(closeDepth,t.depth);area+=t.size*t.size;}
 check(close.size()<=96&&closeDepth>farDepth&&closeDepth==7&&std::abs(area-24.)<1e-10,"orbital page LOD and complete coverage");
 auto desired=terrainTiles({0,0,1.00001},96);auto all=tileHierarchy(desired);
 check(all.size()<=128&&all.size()>=desired.size(),"hierarchy size");
 std::set<std::uint64_t> resident;for(auto t:roots)resident.insert(t.id);
 auto frontier=[&]{return readyTerrainFrontier(desired,[&](auto id){return resident.contains(id);});};
 check(frontier().size()==6,"parent coverage");
 for(auto t:all){
  resident.insert(t.id);auto visible=frontier();double area=0;for(auto v:visible)area+=v.size*v.size;
  check(std::abs(area-24)<1e-10,"incremental complete coverage");
 }
 check(frontier().size()==desired.size(),"full refined frontier");
 std::cout<<"Height tile tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
