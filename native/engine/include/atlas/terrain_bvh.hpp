#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace ua {
struct TraceTriangle {Vec a,b,c,na,nb,nc,color;bool water{};};
struct TraceNode {Vec lo,hi;int first{},count{};};
struct TerrainBvh {
 std::vector<TraceTriangle> triangles;
 std::vector<TraceNode> nodes;
 explicit TerrainBvh(std::vector<TraceTriangle> t):triangles(std::move(t)){
  if(triangles.empty()||triangles.size()>100000)throw std::runtime_error("Invalid terrain ray mesh");
  nodes.reserve(triangles.size());nodes.resize(1);build(0,0,int(triangles.size()));
 }
 private:
 static double axis(Vec p,int k){return k==0?p.x:k==1?p.y:p.z;}
 static Vec minv(Vec a,Vec b){return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)};}
 static Vec maxv(Vec a,Vec b){return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)};}
 void build(int node,int begin,int end){
  const double inf=std::numeric_limits<double>::infinity();
  Vec lo{inf,inf,inf},hi{-inf,-inf,-inf};
  for(int i=begin;i<end;++i){const auto& t=triangles[i];lo=minv(lo,minv(t.a,minv(t.b,t.c)));hi=maxv(hi,maxv(t.a,maxv(t.b,t.c)));}
  if(end-begin<=4){nodes[node]={lo,hi,begin,end-begin};return;}
  Vec extent=hi-lo;int k=extent.x>=extent.y&&extent.x>=extent.z?0:extent.y>=extent.z?1:2;
  int mid=begin+(end-begin)/2,left=int(nodes.size());
  std::nth_element(triangles.begin()+begin,triangles.begin()+mid,triangles.begin()+end,[&](auto& a,auto& b){return axis(a.a+a.b+a.c,k)<axis(b.a+b.b+b.c,k);});
  nodes[node]={lo,hi,left,0};nodes.resize(nodes.size()+2);
  build(left,begin,mid);build(left+1,mid,end);
 }
};
inline std::optional<double> traceTriangle(Vec o,Vec d,const TraceTriangle& tri){
 Vec a=tri.b-tri.a,b=tri.c-tri.a,p=d.cross(b);double det=a.dot(p);
 if(std::abs(det)<1e-12)return {};Vec s=o-tri.a;double u=s.dot(p)/det;if(u<0||u>1)return {};
 Vec q=s.cross(a);double v=d.dot(q)/det,t=b.dot(q)/det;if(v<0||u+v>1||t<=1e-7)return {};return t;
}
}
