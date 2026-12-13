#include "atlas/materials.hpp"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
namespace ua {
namespace {
double smooth(double t){return t*t*(3-2*t);}
double mix(double a,double b,double t){return a+(b-a)*t;}
std::uint32_t hash(int x,int y,int seed){
 std::uint32_t h=std::uint32_t(x)*0x8da6b343u^std::uint32_t(y)*0xd8163841u^std::uint32_t(seed)*0xcb1ab31fu;
 h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;return h^(h>>16);
}
int wrap(int x,int n){return (x%n+n)%n;}
double value(double u,double v,int n,int seed){
 double x=u*n,y=v*n;int i=int(std::floor(x)),j=int(std::floor(y));
 auto at=[&](int a,int b){return double(hash(wrap(a,n),wrap(b,n),seed))/4294967295.;};
 return mix(mix(at(i,j),at(i+1,j),smooth(x-i)),mix(at(i,j+1),at(i+1,j+1),smooth(x-i)),smooth(y-j));
}
// Periodic, jittered grains: raised rounded cores and narrow boundaries.
// Cell identities wrap, while the distance is evaluated in the local tile.
double grains(double u,double v,int n,int seed){
 double x=u*n,y=v*n;int i=int(std::floor(x)),j=int(std::floor(y));
 double first=10.,second=10.;
 for(int b=-1;b<=1;++b)for(int a=-1;a<=1;++a){
  int ix=i+a,iy=j+b;
  double px=ix+.20+.60*double(hash(wrap(ix,n),wrap(iy,n),seed))/4294967295.;
  double py=iy+.20+.60*double(hash(wrap(ix,n),wrap(iy,n),seed+19))/4294967295.;
  double q=(x-px)*(x-px)+(y-py)*(y-py);
  if(q<first){second=first;first=q;}else second=std::min(second,q);
 }
 double core=std::exp(-first*4.5);
 double ridge=smooth(std::clamp((std::sqrt(second)-std::sqrt(first))/.24,0.,1.));
 return core*(.35+.65*ridge);
}
double height(int k,double u,double v){
 u-=std::floor(u);v-=std::floor(v);int seed=41+k*37;
 double a=value(u,v,8,seed),b=value(u,v,16,seed+7),c=value(u,v,32,seed+11),d=value(u,v,64,seed+13);
 double f=.48*a+.27*b+.16*c+.09*d;
 switch(k){
 case 0:return std::clamp(.36*(1-std::abs(2*a-1))+.30*f+.34*grains(u,v,8,seed+21),0.,1.); // fractured stones
 case 1:return .46+.23*std::sin(2*pi*(8*v+2*u+.4*a+.12*b))+.14*(b-.5)+.10*(d-.5); // irregular dune ripples
 case 2:return .52+.20*(a-.5)+.14*(c-.5)+.12*grains(u,v,32,seed+21); // fine powder
 case 3:return .7-.36*std::exp(-std::pow((a-.5)*12,2))+.12*(c-.5); // ice fissures
 case 4:return .62*f+.38*grains(u,v,16,seed+21); // aggregated soil
 default:return std::clamp(.52*f+.48*grains(u,v,16,seed+21),0.,1.); // pebbly regolith
 }
}
unsigned char byte(double x){return static_cast<unsigned char>(std::lround(255*std::clamp(x,0.,1.)));}
}
MaterialSample sampleGroundMaterial(GroundMaterial material,double u,double v){
 int k=int(material);if(k<0||k>=materialCount||!std::isfinite(u)||!std::isfinite(v))throw std::range_error("Invalid material sample");
 u-=std::floor(u);v-=std::floor(v);
 const auto& p=groundMaterials[k];constexpr double eps=1./materialResolution;
 double h=height(k,u,v),grain=value(u,v,64,109+k*7);
 double dx=(height(k,u+eps,v)-height(k,u-eps,v))*p.reliefM/(2*eps*p.periodM);
 double dy=(height(k,u,v+eps)-height(k,u,v-eps))*p.reliefM/(2*eps*p.periodM);
 double modulation=std::clamp(.68+.59*h+.12*(grain-.5),.55,1.35);
 double rough=std::clamp(p.roughness+.16*(h-.5)+.06*(grain-.5),.12,.99);
 return {modulation,h,std::clamp(dx,-1.,1.),std::clamp(dy,-1.,1.),rough,std::clamp(.63+.45*h,.55,1.)};
}
MaterialAtlas buildMaterialAtlas(){
 MaterialAtlas a;std::size_t n=std::size_t(materialWidth)*materialHeight*4;a.color.resize(n);a.response.resize(n);
 for(int k=0;k<materialCount;++k)for(int y=0;y<materialSide;++y)for(int x=0;x<materialSide;++x){
  auto s=sampleGroundMaterial(GroundMaterial(k),(x-.5)/materialResolution,(y-.5)/materialResolution);
  std::size_t i=(std::size_t(k/materialColumns*materialSide+y)*materialWidth+k%materialColumns*materialSide+x)*4;
  a.color[i]=a.color[i+1]=a.color[i+2]=byte(s.modulation/1.5);a.color[i+3]=byte(s.height);
  a.response[i]=byte(.5+.5*s.dx);a.response[i+1]=byte(.5+.5*s.dy);a.response[i+2]=byte(s.roughness);a.response[i+3]=byte(s.occlusion);
 }return a;
}
}
