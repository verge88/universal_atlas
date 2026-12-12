#include "atlas/vegetation.hpp"
#include "atlas/terrain.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
namespace ua {
namespace {
constexpr std::array<Vec,6> normals={Vec{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
constexpr std::array<Vec,6> axesU={Vec{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
constexpr std::array<Vec,6> axesV={Vec{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};
std::uint64_t mix(std::uint64_t v){v+=0x9e3779b97f4a7c15ULL;v=(v^(v>>30))*0xbf58476d1ce4e5b9ULL;v=(v^(v>>27))*0x94d049bb133111ebULL;return v^(v>>31);}
double rand01(std::uint64_t v){return double(mix(v)>>11)*0x1.0p-53;}
struct Tier {double spacing,range;int slots;};
constexpr Tier tiers[]={{20.,650.,1},{7.,160.,1},{1.6,32.,1}};
bool green(ExoRegion r){return r==ExoRegion::forestlike||r==ExoRegion::grasslike||r==ExoRegion::tundra;}
}
double scatterRange(ScatterKind kind){switch(kind){case ScatterKind::tree:return 650.;case ScatterKind::rock:return 650.;case ScatterKind::shrub:return 160.;case ScatterKind::grass:return 32.;}return 0.;}
ScatterBatch scatterSurface(unsigned seed,double radius,Vec observer,int quality,const ScatterSampler& sample){
 ScatterBatch out;out.anchor=observer;if(!sample||!(radius>0)||!std::isfinite(radius)||observer.length()==0)return out;
 quality=std::clamp(quality,0,2);Vec center=observer.unit();
 // Stable IDs do not depend on camera, quality or scheduling. Higher quality
 // only admits more of the same candidates.
 std::array<std::vector<std::pair<double,SurfaceInstance>>,3> candidates;
 for(int tier=0;tier<3;++tier){
  if(tier==2&&quality==0)continue;
  const auto spec=tiers[tier];double range=spec.range+35.;
  if(observer.length()-radius>radius*.006+range+100.)continue;
  int n=int(std::clamp(std::ceil(2*radius/spec.spacing),8.,2e8));double step=2./n;
  // Projection derivatives are bounded by 3 on the visible cube faces.
  double margin=3.5*range/radius+2*step;
  for(int face=0;face<6;++face){
   double den=center.dot(normals[face]);if(den<.55)continue;
   double u=center.dot(axesU[face])/den,v=center.dot(axesV[face])/den;
   if(std::abs(u)>1+margin||std::abs(v)>1+margin)continue;
   auto cell=[&](double a){return std::clamp(int(std::floor((a+1)/step)),0,n-1);};
   for(int y=cell(v-margin);y<=cell(v+margin);++y)for(int x=cell(u-margin);x<=cell(u+margin);++x){
    auto id=mix(std::uint64_t(seed)^mix(std::uint64_t(face+6*tier))^mix(std::uint64_t(x)+0x714acdeULL)^mix(std::uint64_t(y)+0xb24ad19ULL));
    double admission=rand01(id+1);if(admission>(quality==0?.48:quality==1?.76:1.))continue;
    Vec d=cubeDirection(face,-1+(x+.12+.76*rand01(id+2))*step,-1+(y+.12+.76*rand01(id+3))*step);
    if((d-center).length()*radius>range)continue;
    auto site=sample(d);if(!std::isfinite(site.bed)||!std::isfinite(site.water)||site.water>.01)continue;
    Vec position=d*(radius+site.bed);double distance=(position-observer).length();if(distance>range)continue;
    auto r=site.region;double density=rand01(id+4),bank=std::clamp(site.riparian,0.,1.);ScatterKind kind=ScatterKind::rock;
    if(tier==0){
     if(r==ExoRegion::forestlike&&density<.86)kind=ScatterKind::tree;
     else if(r==ExoRegion::grasslike&&density<.09+.18*bank)kind=ScatterKind::tree;
     else if(density>(green(r)?.16:.47)||r==ExoRegion::lava||r==ExoRegion::deepWater||r==ExoRegion::shallowWater||r==ExoRegion::lake||r==ExoRegion::river)continue;
    }else if(tier==1){if(!green(r)||density>std::min(.95,(r==ExoRegion::forestlike?.55:.32)+.28*bank))continue;kind=ScatterKind::shrub;}
    else{if(!green(r)||density>std::min(.96,(r==ExoRegion::tundra?.22:.68)+.23*bank))continue;kind=ScatterKind::grass;}
    // Reject steep terrain using fixed metre offsets, independent of terrain LOD.
    Vec east=(std::abs(d.y)<.9?Vec{0,1,0}:Vec{1,0,0}).cross(d).unit(),north=d.cross(east);
    if(kind==ScatterKind::tree||kind==ScatterKind::shrub){
     double eps=4./radius;
     auto a=sample((d+east*eps).unit()),b=sample((d+north*eps).unit());
     if(std::hypot(a.bed-site.bed,b.bed-site.bed)>3.2||a.water>.01||b.water>.01)continue;
    }
    SurfaceInstance p;p.id=id;p.kind=kind;p.position=position;p.angle=2*pi*rand01(id+5);
    double q=rand01(id+6),shade=.75+.45*rand01(id+7);
    switch(kind){
    case ScatterKind::tree:p.height=4+13*q;p.width=p.height*(.26+.2*rand01(id+8));p.color=Vec{.12,.32,.11}*shade;break;
    case ScatterKind::shrub:p.height=.4+1.4*q;p.width=p.height*1.1;p.color=Vec{.24,.39,.13}*shade;break;
    case ScatterKind::grass:p.height=.12+.48*q;p.width=.15+.32*q;p.color=Vec{.31,.45,.17}*shade;break;
    case ScatterKind::rock:p.height=.25+2.6*q*q;p.width=p.height*1.3;p.color=Vec{.40,.36,.31}*shade;break;
    }
    if(r==ExoRegion::tundra&&kind!=ScatterKind::rock)p.color=Vec{.38,.36,.19}*shade;
    candidates[tier].push_back({distance,p});
   }
  }
 }
 constexpr int limits[3][3]={{250,160,0},{650,450,700},{1200,850,1800}};
 for(int tier=0;tier<3;++tier){
  auto& v=candidates[tier];std::sort(v.begin(),v.end(),[](const auto& a,const auto& b){return a.first==b.first?a.second.id<b.second.id:a.first<b.first;});
  v.resize(std::min(v.size(),std::size_t(limits[quality][tier])));for(auto& x:v)out.instances.push_back(x.second);
 }
 return out;
}
ScatterBatch exoScatter(const ExoSurface& model,Vec observer,int quality){
 if(!model.solid())return {observer,{}};
 auto hydro=model.ocean()?model.hydrology():nullptr;
 return scatterSurface(model.seed,model.radiusM,observer,quality,[&](Vec d){
  double h=model.height(d),bank=0.;
  if(hydro){auto s=hydro->sample(d);bank=std::clamp((s.runoff-3.)/24.,0.,1.);}
  return ScatterSite{h,model.waterDepth(d,h),model.region(d),bank};
 });
}
}
