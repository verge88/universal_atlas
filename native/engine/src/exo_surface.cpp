#include "atlas/exo_surface.hpp"
#include "atlas/elevation.hpp"
#include "atlas/stellar.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace ua {
namespace {
std::uint32_t hash(std::uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
double unit(std::uint32_t x){return double(hash(x))/4294967296.;}
double smooth(double t){t=std::clamp(t,0.,1.);return t*t*(3-2*t);}
double noise(Vec p,std::uint32_t seed){
 int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 double a=smooth(p.x-x),b=smooth(p.y-y),c=smooth(p.z-z),v=0;
 for(int i=0;i<2;++i)for(int j=0;j<2;++j)for(int k=0;k<2;++k){
  auto h=seed^std::uint32_t(x+i)*374761393u^std::uint32_t(y+j)*668265263u^std::uint32_t(z+k)*2246822519u;
  v+=(i?a:1-a)*(j?b:1-b)*(k?c:1-c)*(2*unit(h)-1);
 }return v;
}
double fbm(Vec p,std::uint32_t seed,int n=5){
 double s=0,a=1,w=0;for(int i=0;i<n;++i){s+=a*noise(p,seed+unsigned(i)*31337u);w+=a;p=p*2.03;a*=.5;}return s/w;
}
Vec blend(Vec a,Vec b,double t){t=std::clamp(t,0.,1.);return a*(1-t)+b*t;}
double broad(const ExoSurface& m,Vec d){
 Vec q=d*3.1;Vec warp{noise(q,m.seed+9),noise(q,m.seed+19),noise(q,m.seed+29)};
 return fbm(q+warp*.9,m.seed,5);
}
double relief(const ExoSurface& m,Vec d){
 double c=broad(m,d),ridge=1-std::abs(fbm(d*14.,m.seed+77,4));
 double mountains=std::pow(ridge,4)*smooth((c+.12)*3);
 double base=.0015*c+.0013*mountains+.00032*fbm(d*90.,m.seed+317,5);
 switch(m.biome){
 case ExoBiome::ocean:base-=.00055;break;
 case ExoBiome::temperate:base-=.00024;break;
 case ExoBiome::ice:base=.55*base+.00055*fbm(d*35.,m.seed+217,4);break;
 case ExoBiome::volcanic:base=1.5*base+.0008*std::pow(std::max(0.,noise(d*10.,m.seed+417)),2);break;
 case ExoBiome::airless:{
  // Local spherical Voronoi-like impact depressions with raised rims.
  Vec p=d*18.;int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));double crater=0;
  for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j)for(int k=-1;k<=1;++k){
   auto h=m.seed^std::uint32_t(x+i)*73856093u^std::uint32_t(y+j)*19349663u^std::uint32_t(z+k)*83492791u;
   if(unit(h)>.32)continue;
   Vec center{x+i+unit(h+1),y+j+unit(h+2),z+k+unit(h+3)};
   double t=(p-center).length()/(.22+.42*unit(h+4));
   if(t<1.35)crater+=-.0009*std::pow(std::max(0.,1-t*t),2)+.00028*std::exp(-std::pow((t-.97)*8,2));
  }
  base=.45*base+crater;break;
 }
 default:break;
 }return base;
}
}
const char* exoBiomeName(ExoBiome b){
 switch(b){case ExoBiome::airless:return "Airless rocky";case ExoBiome::desert:return "Arid rocky";case ExoBiome::temperate:return "Temperate model";case ExoBiome::ocean:return "Ocean model";case ExoBiome::ice:return "Icy world";case ExoBiome::volcanic:return "Hot volcanic model";case ExoBiome::gas:return "Gas / ice giant";}return "Unknown";
}
int ExoSurface::atmosphereProfile()const{
 switch(biome){case ExoBiome::airless:return 15;case ExoBiome::desert:return 16;case ExoBiome::temperate:case ExoBiome::ocean:return 17;case ExoBiome::ice:return 18;case ExoBiome::volcanic:return 19;case ExoBiome::gas:return 20;}return 15;
}
ExoSurface exoplanetSurface(const Object& o){
 ExoSurface m;std::uint32_t s=2166136261u;for(unsigned char ch:o.id){s^=ch;s*=16777619u;}m.seed=hash(s);
 m.radiusAssumed=!(std::isfinite(o.radiusKm)&&o.radiusKm>0);
 m.radiusM=m.radiusAssumed?6371000.:o.radiusKm*1000.;
 m.temperatureAssumed=!(o.temperatureK>0&&o.hostRadiusKm>0&&o.orbitAu>0);
 if(!m.temperatureAssumed){
  // Zero greenhouse, Bond albedo .3, uniform redistribution; not a measured climate.
  m.irradiance=std::pow(o.hostRadiusKm/solarRadiusKm,2)*std::pow(o.temperatureK/solarTemperature,4)/(o.orbitAu*o.orbitAu);
  m.temperatureK=std::clamp(278.3*std::pow(.7*m.irradiance,.25),20.,3000.);
 }else{
  m.temperatureK=130+480*unit(m.seed+11);m.irradiance=std::pow(m.temperatureK/278.3,4)/.7;
 }
 m.irradiance=std::clamp(m.irradiance,1e-8,1e8);
 double r=m.radiusM/6371000.,q=unit(m.seed+12);
 if(r>=2.5)m.biome=ExoBiome::gas;
 else if(m.temperatureK>750)m.biome=ExoBiome::volcanic;
 else if(m.temperatureK<190)m.biome=ExoBiome::ice;
 else if(r<.55||q<.16)m.biome=ExoBiome::airless;
 else if(m.temperatureK>360||m.temperatureK<235||q<.45)m.biome=ExoBiome::desert;
 else if(q<.70)m.biome=ExoBiome::temperate;
 else m.biome=ExoBiome::ocean;
 return m;
}
double ExoSurface::height(Vec d)const{
 if(!solid())return 0.;d=d.unit();
 // Analytic spherical field; fine octaves are evaluated only for requested
 // terrain vertices, not materialized as a planet-sized bitmap.
 double h=relief(*this,d)+.000035*fbm(d*800.,seed+999,8)+.000002*fbm(d*30000.,seed+731,7);
 return std::clamp(h,-.006,.006)*radiusM;
}
Vec ExoSurface::color(Vec d)const{
 d=d.unit();double c=broad(*this,d),n=.5+.5*fbm(d*28.,seed+561,4);
 double h=solid()?relief(*this,d):0.;
 switch(biome){
 case ExoBiome::gas:{
  double band=.5+.5*std::sin(d.y*39.+2.8*fbm(d*5.,seed+3,4));
  return blend({.31,.44,.62},{.86,.75,.56},.65*band+.35*n);
 }
 case ExoBiome::airless:return blend({.20,.19,.18},{.61,.58,.52},n);
 case ExoBiome::desert:return blend({.37,.19,.10},{.82,.64,.37},n);
 case ExoBiome::volcanic:return blend({.10,.075,.07},{.55,.18,.07},smooth((c+.5)*1.6)*n);
 case ExoBiome::ice:return blend({.34,.49,.59},{.88,.93,.97},smooth(n+.4*std::abs(d.y)));
 case ExoBiome::temperate:case ExoBiome::ocean:{
  if(h<0)return blend({.035,.13,.26},{.09,.32,.40},smooth(1+h*4500));
  Vec land=blend({.37,.30,.18},{.20,.43,.22},n);
  return blend(land,{.84,.89,.92},smooth((std::abs(d.y)-.63)*3.2+h*210));
 }
 }return {1,0,1};
}
std::shared_ptr<const ElevationGrid> exoElevation(const ExoSurface& m){
 if(!m.solid())return {};
 return std::make_shared<const ElevationGrid>(std::function<double(Vec)>([m](Vec p){return m.height(p);}));
}
std::vector<unsigned char> exoColorMap(const ExoSurface& m,int w,int h){
 if(w<4||h<2||w>2048||h>1024||w!=2*h)throw std::range_error("Invalid model map dimensions");
 std::vector<unsigned char> pixels;pixels.reserve(std::size_t(w)*h*4);
 for(int y=0;y<h;++y){double lat=pi*(.5-(y+.5)/h),cl=std::cos(lat);
  for(int x=0;x<w;++x){double lon=2*pi*(.5-(x+.5)/w);Vec d{cl*std::cos(lon),std::sin(lat),cl*std::sin(lon)};
   auto c=m.color(d);for(double v:{c.x,c.y,c.z})pixels.push_back(static_cast<unsigned char>(std::lround(255*std::clamp(v,0.,1.))));pixels.push_back(255);
  }
 }return pixels;
}
}
