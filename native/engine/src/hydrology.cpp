#include "atlas/hydrology.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>
namespace ua {
namespace {
double smooth(double t){t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);}
}
int Hydrology::index(int x,int y)const{
 // Reflect at poles with a half-turn in longitude; wrap the antimeridian.
 while(y<0||y>=h_){if(y<0)y=-y-1;else y=2*h_-y-1;x+=w_/2;}
 return y*w_+(x%w_+w_)%w_;
}
Hydrology::Hydrology(int w,int h,bool wet,const std::function<double(Vec)>& elevation,const std::function<double(Vec)>& rainfall,int erosionSteps):w_(w),h_(h),wet_(wet){
 if(w<8||h<4||w!=2*h||w>512||!elevation||!rainfall||erosionSteps<0||erosionSteps>12)throw std::range_error("Invalid drainage grid");
 cells_.resize(std::size_t(w)*h);directions_.resize(cells_.size());
 for(int y=0;y<h;++y){double lat=pi*(.5-(y+.5)/h),cl=std::cos(lat);
  for(int x=0;x<w;++x){int i=index(x,y);double lon=2*pi*(.5-(x+.5)/w);Vec d{cl*std::cos(lon),std::sin(lat),cl*std::sin(lon)};
   directions_[i]=d;auto& c=cells_[i];c.initial=c.bed=elevation(d);c.rain=rainfall(d);c.area=cl;
   if(!std::isfinite(c.bed)||!std::isfinite(c.rain)||c.rain<0)throw std::range_error("Invalid drainage inputs");
  }
 }
 for(int pass=0;pass<erosionSteps;++pass){
  route();std::vector<double> volume(cells_.size(),0.);
  // Stream-power proxy: removal scales with accumulated runoff and slope;
  // every removed volume is deposited in the downstream cell. No hidden sink.
  for(std::size_t i=0;i<cells_.size();++i){const auto& c=cells_[i];if(c.downstream<0||c.bed<=0)continue;
   const auto& d=cells_[std::size_t(c.downstream)];double drop=std::max(0.,c.bed-d.bed);
   double slope=drop/std::max(1e-6,(directions_[i]-directions_[std::size_t(c.downstream)]).length());
   double cut=std::min({.000035,drop*.22,.0012*std::sqrt(c.runoff)*slope});
   double v=cut*c.area;volume[i]-=v;volume[std::size_t(c.downstream)]+=v;
  }
  for(std::size_t i=0;i<cells_.size();++i)cells_[i].bed+=volume[i]/cells_[i].area;
 }
 route();
}
void Hydrology::route(){
 using Item=std::pair<double,int>;std::priority_queue<Item,std::vector<Item>,std::greater<Item>> queue;
 std::vector<unsigned char> visited(cells_.size(),0);std::vector<int> order;order.reserve(cells_.size());
 auto seed=[&](int i){auto& c=cells_[i];visited[i]=1;c.spill=c.bed;c.downstream=-1;c.basin=i;queue.push({c.spill,i});};
 for(auto& c:cells_){c.downstream=c.basin=c.rank=-1;c.runoff=c.rain*c.area;}
 if(wet_)for(int i=0;i<int(cells_.size());++i)if(cells_[i].bed<=0)seed(i);
 if(queue.empty()){int lowest=int(std::min_element(cells_.begin(),cells_.end(),[](const auto& a,const auto& b){return a.bed<b.bed;})-cells_.begin());seed(lowest);}
 while(!queue.empty()){
  auto [level,i]=queue.top();queue.pop();auto& c=cells_[i];c.rank=int(order.size());order.push_back(i);
  int x=i%w_,y=i/w_;
  for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){if(!dx&&!dy)continue;int j=index(x+dx,y+dy);if(visited[j])continue;
   visited[j]=1;auto& n=cells_[j];n.spill=std::max(level,n.bed);n.downstream=i;n.basin=c.basin;queue.push({n.spill,j});
  }
 }
 // Reverse flood order is a topological traversal even on level lake surfaces.
 for(auto it=order.rbegin();it!=order.rend();++it){auto& c=cells_[*it];if(c.downstream>=0)cells_[c.downstream].runoff+=c.runoff;}
}
HydroSample Hydrology::sample(Vec d)const{
 d=d.unit();double lon=std::atan2(d.z,d.x),lat=std::asin(std::clamp(d.y,-1.,1.));
 double x=(.5-lon/(2*pi))*w_-.5,y=(.5-lat/pi)*h_-.5;
 int ix=int(std::floor(x)),iy=int(std::floor(y));double fx=x-ix,fy=y-iy;HydroSample s;double level=0.;
 for(int j=0;j<2;++j)for(int i=0;i<2;++i){const auto& c=cells_[index(ix+i,iy+j)];double weight=(i?fx:1-fx)*(j?fy:1-fy);
  s.bedDelta+=weight*(c.bed-c.initial);s.runoff+=weight*c.runoff;
  if(wet_&&c.bed>0&&c.spill-c.bed>1e-6){s.lakeMask+=weight;level+=weight*c.spill;}
 }
 if(s.lakeMask>0)s.lakeLevel=level/s.lakeMask;
 s.basin=cells_[index(int(std::floor(x+.5)),int(std::floor(y+.5)))].basin;
 // Narrow channel profiles follow actual routed edges, not random contours.
 // Three-by-three cell neighbourhood plus a one-cell margin captures crossings.
 for(int j=-1;j<=2;++j)for(int i=-1;i<=2;++i){int k=index(ix+i,iy+j);const auto& c=cells_[k];
  if(c.downstream<0||c.bed<=0||c.runoff<6.||c.spill-c.bed>1e-6)continue;
  Vec a=directions_[k],b=directions_[c.downstream],ab=b-a;double len2=ab.dot(ab);
  if(len2<1e-12)continue;double t=std::clamp((d-a).dot(ab)/len2,0.,1.);
  double distance=(d-(a+ab*t).unit()).length();
  double width=std::min(.0018,.00020*std::sqrt(c.runoff));double f=1.-smooth(distance/width);
  if(f>s.river){s.river=f;s.riverDepth=std::min(.000075,.0000025*std::sqrt(c.runoff));}
 }
 return s;
}
}
