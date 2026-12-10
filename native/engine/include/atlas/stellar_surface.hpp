#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <cstdint>
namespace ua {
// Derived from the compatibility renderer in 3a6a4d5, now shared with
// deterministic CPU tests. All fields are visual and do not alter luminosity.
inline std::uint32_t stellarSeed(const Object& star){
 std::uint32_t seed=2166136261u;
 for(unsigned char ch:star.id){seed^=ch;seed*=16777619u;}
 return seed;
}
inline double smoothUnit(double x){
 x=std::clamp(x,0.,1.);
 return x*x*(3.-2.*x);
}
inline double surfaceNoise(Vec p,std::uint32_t seed){
 const int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 const double u=smoothUnit(p.x-x),v=smoothUnit(p.y-y),w=smoothUnit(p.z-z);
 auto sample=[&](int i,int j,int k){
  std::uint32_t h=seed^(std::uint32_t(x+i)*73856093u)^(std::uint32_t(y+j)*19349663u)^(std::uint32_t(z+k)*83492791u);
  h=(h^(h>>16))*0x7feb352du;
  h=(h^(h>>15))*0x846ca68bu;
  return double(h>>16)/65535.;
 };
 auto slice=[&](int k){
  return std::lerp(std::lerp(sample(0,0,k),sample(1,0,k),u),
                   std::lerp(sample(0,1,k),sample(1,1,k),u),v);
 };
 return std::lerp(slice(0),slice(1),w);
}

struct PhotosphereSample {double lane,heat,spots,faculae;};
inline PhotosphereSample compatibilityPhotosphere(Vec normal,std::uint32_t seed,double time,double fine,double activity){
 double angle=.035*time*(1.-.24*normal.y*normal.y),c=std::cos(angle),ss=std::sin(angle);
 Vec q{c*normal.x+ss*normal.z,normal.y,-ss*normal.x+c*normal.z};
 double flow=surfaceNoise(q*6.+Vec{time*.24,0.,0.},seed)-.5;
 Vec warped=q+Vec{flow*.037,flow*-.025,flow*.018};
 double cell=surfaceNoise(warped*14.+Vec{0.,time*.65,0.},seed);
 double fineCell=surfaceNoise(warped*38.+Vec{0.,0.,time*.93},seed^0x2479u);
 double lane=std::lerp(smoothUnit(std::abs(cell-.5)*8.),smoothUnit(std::abs(fineCell-.5)*9.),std::clamp(fine,0.,1.)*.65);
 double region=surfaceNoise(q*5.+Vec{time*.026,0.,0.},seed^0x37a2u);
 double spots=smoothUnit((region-.70)*7.)*(.55+.45*surfaceNoise(q*23.,seed^0x5219u));
 double facula=smoothUnit((region-.56)*8.)*(1.-smoothUnit((region-.76)*9.));
 double heat=std::clamp(.46+.68*lane+.22*cell-.36*spots*std::clamp(activity,0.,2.)+.12*facula*std::clamp(activity,0.,2.),.17,1.55);
 return {lane,heat,spots,facula};
}
// Camera-space unit sphere. Only the antialiasing edge may be translucent.
struct PhotosphereHit {Vec normal;double mu,coverage;};
inline std::optional<PhotosphereHit> compatibilitySphereHit(Vec center,Vec ray,double footprint){
 double near=ray.dot(center);Vec p=ray*near-center;double impact=p.length();
 double width=std::max(1e-6,footprint);
 if(near<=0.||impact>=1.+width*.5)return {};
 double coverage=std::clamp((1.-impact)/width+.5,0.,1.);
 Vec n=(p-ray*std::sqrt(std::max(0.,1.-impact*impact))).unit();
 return PhotosphereHit{n,std::max(0.,-ray.dot(n)),coverage};
}
}
