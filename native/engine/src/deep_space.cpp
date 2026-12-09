#include "atlas/deep_space.hpp"
#include <algorithm>
#include <stdexcept>
namespace ua {
namespace {
struct Random {
 std::uint32_t state;
 double next(){state+=0x6d2b79f5u;auto x=state;x=(x^(x>>15))*(x|1u);x^=x+(x^(x>>7))*(x|61u);return double(x^(x>>14))/4294967296.;}
 double normal(){return std::clamp(std::sqrt(-2*std::log(std::max(1e-12,next())))*std::cos(2*pi*next()),-3.5,3.5);}
};
}
const char* deepName(DeepKind k){switch(k){case DeepKind::spiral:return "Spiral galaxy";case DeepKind::elliptical:return "Elliptical galaxy";case DeepKind::irregular:return "Irregular galaxy";case DeepKind::cluster:return "Globular cluster";case DeepKind::nebula:return "Emission nebula";}return "Unknown";}
std::uint32_t deepSeed(std::string_view id){std::uint32_t h=2166136261u;for(unsigned char c:id)h=(h^c)*16777619u;return h;}
std::vector<Vec> generateDeepPoints(DeepKind k,std::uint32_t seed,std::size_t count){
 if(count>65536)throw std::range_error("Deep point budget");
 Random rng{seed};std::vector<Vec> points;points.reserve(count);
 for(std::size_t i=0;i<count;++i){
  Vec p{};
  if(k==DeepKind::spiral){
   if(rng.next()<.18)p={rng.normal()*.13,rng.normal()*.09,rng.normal()*.13};
   else{double r=.04+.96*std::sqrt(rng.next()),a=double(i%4)*pi/2+5.4*r+rng.normal()*(.13+.10*r);p={r*std::cos(a),rng.normal()*(.018+.018*r),r*std::sin(a)};}
  }else if(k==DeepKind::elliptical){p={rng.normal()*.31,rng.normal()*.18,rng.normal()*.25};}
  else if(k==DeepKind::irregular){double a=rng.next()*2*pi,r=std::sqrt(rng.next())*.85;p={r*std::cos(a)+rng.normal()*.09,rng.normal()*.09,r*std::sin(a)*.64+rng.normal()*.06};}
  else if(k==DeepKind::cluster){
   // Truncated Plummer-like radial distribution; no dynamical equilibrium claimed.
   double u=.01+.98*rng.next(),r=std::min(1.25,.18/std::sqrt(std::pow(u,-2./3)-1)),y=2*rng.next()-1,a=rng.next()*2*pi,s=std::sqrt(1-y*y);
   p={r*s*std::cos(a),r*y,r*s*std::sin(a)};
  }else{p={rng.normal()*.3,rng.normal()*.3,rng.normal()*.3};}
  double len=p.length();if(len>1.3)p=p*(1.3/len);
  points.push_back(p);
 }
 return points;
}
}
