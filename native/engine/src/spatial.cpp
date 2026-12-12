#include "atlas/spatial.hpp"
#include "atlas/minor.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <stdexcept>
namespace ua {
namespace {
constexpr std::size_t leafCapacity=128;
constexpr int maxDepth=24;
std::uint64_t mix(std::uint64_t n){n=(n^(n>>30))*0xbf58476d1ce4e5b9ULL;n=(n^(n>>27))*0x94d049bb133111ebULL;return n^(n>>31);}
}
bool isGaia(const Object& o){return o.kind==Kind::star&&o.source.rfind("ESA Gaia DR",0)==0;}
bool inLayer(const Object& o,Mode mode,bool gaia,int filter){
 if(o.localBody||!visible(o,mode)||(filter&&int(o.kind)+1!=filter))return false;
 if(o.kind!=Kind::star||isProcedural(o))return true;
 // The Sun is a common anchor; never combine unmatched Gaia and HYG sources.
 return o.id=="Sun"||isGaia(o)==gaia;
}
SpatialIndex::SpatialIndex(const std::vector<Object>& objects,bool proceduralOnly,std::size_t first,bool streaming):proceduralOnly_(proceduralOnly),streaming_(streaming){
 roots_.fill(-1);
 std::array<std::vector<std::size_t>,14> groups;
 for(std::size_t i=first;i<objects.size();++i){
  const auto& o=objects[i];if(o.localBody||isMinor(o.kind)||isProcedural(o)!=proceduralOnly_)continue;
  if(o.kind==Kind::nebula){groups[7].push_back(i);continue;}
  if(o.kind==Kind::cluster){groups[8].push_back(i);continue;}
  if(int(o.kind)>=int(Kind::galaxyCluster)){groups[9+int(o.kind)-int(Kind::galaxyCluster)].push_back(i);continue;}
  if(o.kind==Kind::galaxy){groups[6].push_back(i);continue;}

  if(!visible(o,Mode::galactic)){if(proceduralOnly_&&o.kind==Kind::star)groups[13].push_back(i);continue;}
  if(o.kind==Kind::exoplanet){groups[5].push_back(i);if(visible(o,Mode::local))groups[2].push_back(i);continue;}
  const bool local=visible(o,Mode::local);
  if(!isGaia(o)||o.id=="Sun"){groups[3].push_back(i);if(local)groups[0].push_back(i);}
  if(isGaia(o)||o.id=="Sun"){groups[4].push_back(i);if(local)groups[1].push_back(i);}
 }
 for(std::size_t g=0;g<groups.size();++g){
  auto& ids=groups[g];if(ids.empty())continue;
  // Stable pseudorandom order makes parent samples reproducible and spatially unbiased by file order.
  std::sort(ids.begin(),ids.end(),[](auto a,auto b){return mix(a)<mix(b);});
  Vec lo=objects[ids[0]].position,hi=lo;
  for(auto id:ids){Vec p=objects[id].position;lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
  Vec center=(lo+hi)*.5;double half=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z,1e-9})*.500001;
  roots_[g]=build(objects,ids,center,half,0);
 }
}
int SpatialIndex::build(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,Vec center,double half,int depth){
 const int idx=int(nodes_.size());nodes_.emplace_back();
 nodes_[idx].center=center;nodes_[idx].half=half;
 Vec lo=objects[ids[0]].position,hi=lo;
 for(auto id:ids){Vec p=objects[id].position;lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
 nodes_[idx].boundsCenter=(lo+hi)*.5;nodes_[idx].boundsHalf=(hi-lo)*.5;
 nodes_[idx].sample.assign(ids.begin(),ids.begin()+std::min(ids.size(),leafCapacity));
 if(ids.size()<=leafCapacity||depth>=maxDepth)return idx;
 std::array<std::vector<std::size_t>,8> buckets;
 for(auto id:ids){Vec p=objects[id].position;int k=int(p.x>=center.x)|int(p.y>=center.y)*2|int(p.z>=center.z)*4;buckets[k].push_back(id);}
 const double q=half*.5;
 for(int k=0;k<8;++k){if(buckets[k].empty())continue;
  Vec c=center+Vec{(k&1)?q:-q,(k&2)?q:-q,(k&4)?q:-q};
  int child=build(objects,buckets[k],c,q,depth+1);
  nodes_[idx].children[k]=child;
 }
 return idx;
}
SpatialSelection SpatialIndex::select(const Camera& cam,Mode mode,bool gaia,int filter,int w,int h,std::size_t budget,double threshold)const{
 SpatialSelection result;if(w<=0||h<=0||budget==0)return result;
 const Vec f=cam.forward(),r=cam.right(),u=cam.up();
 const double ty=std::tan(pi/6),tx=ty*double(w)/h,k=h/(2*ty);
 auto radius=[](const Node& n){return n.boundsHalf.length();};
 auto intersects=[&](const Node& n){Vec d=n.boundsCenter-cam.position;
  auto inside=[&](Vec plane,double limit){double support=std::abs(plane.x)*n.boundsHalf.x+std::abs(plane.y)*n.boundsHalf.y+std::abs(plane.z)*n.boundsHalf.z;return d.dot(plane)+support>=limit;};
  return inside(f,1e-12)&&inside(f*tx+r,0)&&inside(f*tx-r,0)&&inside(f*ty+u,0)&&inside(f*ty-u,0);
 };
 auto score=[&](const Node& n){return radius(n)*k/std::max(1e-12,(n.boundsCenter-cam.position).length()-radius(n));};
 struct Entry{int id;bool active;};
 std::vector<Entry> frontier;
 // A max-heap replaces the full frontier scan for every refinement. Ties use
 // insertion order so a stationary camera retains deterministic point order.
 using Candidate=std::pair<double,std::size_t>;
 auto priority=[](Candidate a,Candidate b){return a.first!=b.first?a.first<b.first:a.second>b.second;};
 std::priority_queue<Candidate,std::vector<Candidate>,decltype(priority)> pending(priority);
 std::size_t count=0;
 auto append=[&](int id){
  auto index=frontier.size();frontier.push_back({id,true});
  const auto& n=nodes_[id];
  if(std::any_of(n.children.begin(),n.children.end(),[](int c){return c>=0;})){
   double value=score(n);if(value>threshold)pending.push({value,index});
  }
 };
 auto addRoot=[&](int g){int id=roots_[g];if(id<0)return;if(!intersects(nodes_[id])){++result.culled;return;}append(id);count+=nodes_[id].sample.size();};
 auto addKind=[&](int g,Kind kind){if(filter==0||filter==int(kind)+1)addRoot(g);};
 if(proceduralOnly_)gaia=false;
 if(mode==Mode::universe){
  // Host coordinates are survey annotations, not luminous stars. Keep them
  // out of the photographic sky; explicit Hosts mode still selects them.
  if(filter==0||filter==1)addRoot(gaia?4:3);if(filter==2)addRoot(5);if(filter==0||filter==3)addRoot(6);
  if(proceduralOnly_&&(streaming_||(cam.position.length()>100000&&cam.position.length()<5e7)))addKind(13,Kind::star);
  addKind(7,Kind::nebula);addKind(8,Kind::cluster);for(int k=int(Kind::galaxyCluster);k<kindCount;++k)addKind(9+k-int(Kind::galaxyCluster),Kind(k));
 }else if(mode==Mode::local||mode==Mode::galactic){
  int offset=mode==Mode::local?0:3;if(filter==0||filter==1)addRoot(offset+(gaia?1:0));if(filter==2)addRoot(offset+2);
 }else if(mode==Mode::cosmic){addKind(6,Kind::galaxy);addKind(9,Kind::galaxyCluster);addKind(10,Kind::quasar);}
 // Refine highest projected-size nodes, replacing parents atomically with visible children.
 while(!pending.empty()){
  const auto best=pending.top().second;pending.pop();
  const auto& n=nodes_[frontier[best].id];
  std::array<int,8> children{};std::size_t childCount=0,next=0;
  for(int id:n.children)if(id>=0){if(intersects(nodes_[id])){children[childCount++]=id;next+=nodes_[id].sample.size();}else ++result.culled;}
  if(count-n.sample.size()+next>budget)continue;
  count=count-n.sample.size()+next;frontier[best].active=false;
  for(std::size_t i=0;i<childCount;++i)append(children[i]);
 }
 result.tiles=std::count_if(frontier.begin(),frontier.end(),[](Entry e){return e.active;});result.indices.reserve(std::min(count,budget));
 for(auto item:frontier)if(item.active)for(auto id:nodes_[item.id].sample){if(result.indices.size()==budget)return result;result.indices.push_back(id);}
 return result;
}
SpatialSelection selectCombined(const SpatialIndex& observed,const SpatialIndex* generated,const Camera& cam,Mode mode,bool gaia,int filter,int w,int h,std::size_t budget){
 if(!generated||budget<4)return observed.select(cam,mode,gaia,filter,w,h,budget);
 const auto realBudget=budget-budget/4;
 auto real=observed.select(cam,mode,gaia,filter,w,h,realBudget);
 auto model=generated->select(cam,mode,false,filter,w,h,budget-real.indices.size());
 if(model.indices.empty())return observed.select(cam,mode,gaia,filter,w,h,budget);
 real.tiles+=model.tiles;real.culled+=model.culled;
 real.indices.insert(real.indices.end(),model.indices.begin(),model.indices.end());return real;
}
}
