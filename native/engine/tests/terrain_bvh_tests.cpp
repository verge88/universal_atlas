#include "atlas/terrain_bvh.hpp"
#include <iostream>
using namespace ua;
int main(){try{
 std::vector<TraceTriangle> t;
 for(int i=0;i<64;++i)t.push_back({{double(i),0,1},{double(i)+.9,0,1},{double(i),.9,1},{0,0,1},{0,0,1},{0,0,1},{1,1,1},false});
 auto hit=traceTriangle({.1,.1,0},{0,0,1},t[0]);if(!hit||std::abs(*hit-1)>1e-12||traceTriangle({2,2,0},{0,0,1},t[0]))throw std::runtime_error("triangle intersection");
 TerrainBvh bvh(std::move(t));int count=0;
 for(auto n:bvh.nodes){if(n.count){if(n.count>4||n.first+n.count>int(bvh.triangles.size()))throw std::runtime_error("leaf range");count+=n.count;
  for(int i=n.first;i<n.first+n.count;++i)for(auto p:{bvh.triangles[i].a,bvh.triangles[i].b,bvh.triangles[i].c})if(p.x<n.lo.x||p.x>n.hi.x||p.y<n.lo.y||p.y>n.hi.y||p.z<n.lo.z||p.z>n.hi.z)throw std::runtime_error("leaf bounds");
 }else if(n.first<=0||n.first+1>=int(bvh.nodes.size()))throw std::runtime_error("child range");}
 if(count!=64||bvh.nodes[0].lo.x!=0||bvh.nodes[0].hi.x<63.8)throw std::runtime_error("BVH coverage");
 std::cout<<"Terrain BVH tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
