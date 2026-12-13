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
    else{
     if(green(r)&&density<std::min(.96,(r==ExoRegion::tundra?.22:.68)+.23*bank))kind=ScatterKind::grass;
     else if(density<.45&&!green(r)&&r!=ExoRegion::lava&&r!=ExoRegion::deepWater&&r!=ExoRegion::shallowWater&&r!=ExoRegion::lake&&r!=ExoRegion::river)kind=ScatterKind::rock;
     else continue;
    }
    // Reject steep terrain using fixed metre offsets, independent of terrain LOD.
    Vec east=(std::abs(d.y)<.9?Vec{0,1,0}:Vec{1,0,0}).cross(d).unit(),north=d.cross(east);
    if(kind==ScatterKind::tree||kind==ScatterKind::shrub){
     double eps=4./radius;
     auto a=sample((d+east*eps).unit()),b=sample((d+north*eps).unit());
     if(std::hypot(a.bed-site.bed,b.bed-site.bed)>3.2||a.water>.01||b.water>.01)continue;
    }
    SurfaceInstance p;p.id=id;p.kind=kind;p.position=position;p.angle=2*pi*rand01(id+5);p.range=spec.range;
    double q=rand01(id+6),shade=.75+.45*rand01(id+7);
    switch(kind){
    case ScatterKind::tree:p.height=4+13*q;p.width=p.height*(.26+.2*rand01(id+8));p.color=Vec{.16,.27,.12}*shade;break;
    case ScatterKind::shrub:p.height=.4+1.4*q;p.width=p.height*1.1;p.color=Vec{.24,.32,.17}*shade;break;
    case ScatterKind::grass:p.height=.12+.48*q;p.width=.15+.32*q;p.color=Vec{.34,.40,.22}*shade;break;
    case ScatterKind::rock:
     p.height=tier==2?.045+.31*q*q:.25+2.6*q*q;
     if(tier==0&&rand01(id+9)<.035)p.height=6.+16.*q;
     p.width=p.height*(.75+1.15*rand01(id+10));
     p.color=(r==ExoRegion::basalt?Vec{.25,.23,.22}:r==ExoRegion::glacier||r==ExoRegion::snow?Vec{.67,.73,.77}:Vec{.40,.36,.31})*shade;break;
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

namespace {
struct GeoBuilder {
 ScatterGeometry out;
 void triangle(Vec a,Vec b,Vec c,Vec color,double range,double fa=0,double fb=0,double fc=0,Vec smoothCenter={},bool smooth=false){
  Vec n=(b-a).cross(c-a).unit();if(n.length()<.5)return;
  for(Vec v:{a,b,c}){Vec vn=smooth?(v-smoothCenter).unit():n;v=v-out.anchor;for(double x:{v.x,v.y,v.z})out.positions.push_back(float(x));
   for(double x:{vn.x,vn.y,vn.z})out.normals.push_back(float(x));
   for(double x:{color.x,color.y,color.z})out.colors.push_back(static_cast<unsigned char>(std::lround(255*std::clamp(x,0.,1.))));out.colors.push_back(255);}
  for(double f:{fa,fb,fc}){out.texcoords.push_back(float(range));out.texcoords.push_back(float(f));}
 }
 // Frustum sides use outward winding; branch ends are covered by foliage.
 void tube(Vec b,Vec t,double w0,double w1,Vec col,double range,int sides,double flex){
  Vec axis=(t-b).unit();if(axis.length()<.5)return;
  Vec u=axis.cross(std::abs(axis.y)<.9?Vec{0,1,0}:Vec{1,0,0}).unit(),v=axis.cross(u);
  for(int j=0;j<sides;++j){double a=2*pi*j/sides,z=2*pi*(j+1)/sides;
   Vec x=u*std::cos(a)+v*std::sin(a),y=u*std::cos(z)+v*std::sin(z);
   triangle(b+x*w0,b+y*w0,t+y*w1,col,range,0,0,flex);
   if(w1>0)triangle(b+x*w0,t+y*w1,t+x*w1,col,range,0,flex,flex);
  }
 }
 void blob(Vec center,Vec up,Vec u,Vec v,double h,double w,Vec color,double range,std::uint64_t id,int sides,int rings,double flex,bool rock){
  std::vector<Vec> points;points.reserve(std::size_t(sides*rings));
  for(int k=0;k<rings;++k){
   double q=double(k)/(rings-1),y=rock?(.02+.91*q):(-.86+1.72*q);
   double profile=rock?(k==0?.72:k==rings-1?.34:std::sin(pi*(.19+.65*q))):std::sqrt(std::max(.08,1-y*y));
   for(int j=0;j<sides;++j){auto n=id+std::uint64_t(k*97+j*11);double a=2*pi*(j+.22*(k&1))/sides;
    Vec radial=u*std::cos(a)+v*std::sin(a);double jitter=.72+.48*rand01(n);
    points.push_back(center+up*(h*(y+.09*(rand01(n+1)-.5)))+radial*(w*profile*jitter));
   }
  }
  for(int k=0;k<rings-1;++k)for(int j=0;j<sides;++j){
   int a=k*sides+j,b=k*sides+(j+1)%sides,c=a+sides,d=b+sides;
   Vec col=color*(.78+.38*rand01(id+std::uint64_t(a)*51));
   triangle(points[a],points[b],points[d],col,range,flex,flex,flex,center,!rock);triangle(points[a],points[d],points[c],col,range,flex,flex,flex,center,!rock);
  }
  Vec top=center+up*(h*(rock?1.:1.)),bottom=center+up*(h*(rock?-.06:-1.));
  for(int j=0;j<sides;++j){int k=(j+1)%sides,base=(rings-1)*sides;triangle(points[base+j],points[base+k],top,color,range,flex,flex,flex,center,!rock);triangle(points[k],points[j],bottom,color*.82,range,flex,flex,flex,center,!rock);}
 }
 void instance(const SurfaceInstance& i,int quality){
  Vec up=i.position.unit(),east=(std::abs(up.y)<.9?Vec{0,1,0}:Vec{1,0,0}).cross(up).unit(),north=up.cross(east);
  Vec u=east*std::cos(i.angle)+north*std::sin(i.angle),v=up.cross(u);
  double dist=(i.position-out.anchor).length(),h=i.height,w=i.width*.5,r=i.range>0?i.range:scatterRange(i.kind);
  Vec b=i.position-up*std::min(.25,h*.13);
  bool close=quality>0&&dist<(quality==2?100.:55.);
  if(i.kind==ScatterKind::rock){
   int sides=close?12:6,rings=close?4:2;
   blob(b,up,u,v,h,w,i.color,r,i.id,sides,rings,0,true);
  }else if(i.kind==ScatterKind::tree){
   tube(b,b+up*h*.94,w*.11,w*.025,{.28,.17,.09},r,close?8:5,.08);
   if(close){
    for(int k=0;k<7;++k){double a=i.angle+k*2.399963,level=.27+.087*k;
     Vec dir=u*std::cos(a)+v*std::sin(a),start=b+up*(h*level);
     double extent=w*(1.-.065*k);Vec end=start+dir*extent+up*h*.11;
     tube(start,end,w*.032,w*.011,{.29,.19,.10},r,5,.3);
     blob(end,up,u,v,h*.14,extent*.72,i.color,r,i.id+std::uint64_t(k)*7919,9,4,.55,false);
     if(quality==2&&dist<45.)for(int j=0;j<18;++j){
      auto id=i.id+std::uint64_t(k*101+j*37);double a=2*pi*rand01(id),z=2*rand01(id+1)-1.;
      Vec radial=(u*std::cos(a)+v*std::sin(a))*std::sqrt(std::max(0.,1-z*z))+up*z;
      Vec center=end+radial*(extent*(.5+.35*rand01(id+2)));
      Vec axis=(up.cross(radial)).unit();if(axis.length()<.5)axis=u;
      double leaf=.13+.22*rand01(id+3);Vec tip=center+radial*leaf,stem=center-radial*leaf*.5,mid=center+up*leaf*.15;
      Vec col=i.color*(.82+.38*rand01(id+4));
      triangle(stem,mid+axis*leaf*.45,tip,col,r,.6,.8,1.);
      triangle(stem,tip,mid-axis*leaf*.45,col*.91,r,.6,1.,.8);
     }
    }
    blob(b+up*h*.84,up,u,v,h*.17,w*.57,i.color*1.1,r,i.id+91,8,3,.65,false);
   }else{
    for(int k=0;k<4;++k){double q=k/4.;blob(b+up*h*(.38+.14*k),up,u,v,h*.19,w*(1.-.7*q),i.color*(.9+.15*q),r,i.id+std::uint64_t(k)*139,7,3,.3+.1*q,false);}
   }
  }else if(i.kind==ScatterKind::shrub){
   blob(b+up*h*.48,up,u,v,h*.53,w,i.color,r,i.id,close?8:5,close?3:2,.65,false);
  }else{
   int blades=close?7:3;
   for(int j=0;j<blades;++j){double a=2*pi*j/blades;Vec axis=u*std::cos(a)+v*std::sin(a);
    double hh=h*(.55+.45*rand01(i.id+j)),ww=w*.25;
    Vec start=b+axis*w*.25,mid=start+up*hh*.56+axis*w*.22,tip=start+up*hh+axis*w*.85;
    Vec across=up.cross(axis)*ww;
    triangle(start-across,start+across,mid+across*.6,i.color*.85,r,0,0,.4);
    triangle(start-across,mid+across*.6,mid-across*.6,i.color,r,0,.4,.4);
    triangle(mid-across*.6,mid+across*.6,tip,i.color*1.12,r,.4,.4,1.);
   }
  }
 }
};
}
ScatterGeometry buildScatterGeometry(const ScatterBatch& batch,int quality){
 GeoBuilder b;b.out.anchor=batch.anchor;b.out.count=batch.instances.size();
 for(const auto& i:batch.instances)b.instance(i,std::clamp(quality,0,2));
 return std::move(b.out);
}
}
