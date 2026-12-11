#pragma once
#include "atlas/core.hpp"
#include "atlas/solar.hpp"
#include "atlas/universe.hpp"
#include "atlas/minor_visual.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>
namespace ua {
struct MinorOrbit {std::string id,name;Kind kind;double epoch,a,e,i,node,peri,mean,radiusKm;};
inline Vec minorPosition(const MinorOrbit& o,double jd){
 // Two-body heliocentric osculating ellipse, ecliptic J2000. Bisection robust near e=1.
 double m=std::remainder((o.mean*pi/180)+(jd-o.epoch)*.01720209895/std::pow(o.a,1.5),2*pi);
 double lo=-pi,hi=pi;for(int k=0;k<55;++k){double mid=(lo+hi)*.5;if(mid-o.e*std::sin(mid)<m)lo=mid;else hi=mid;}
 double E=(lo+hi)*.5,x=o.a*(std::cos(E)-o.e),y=o.a*std::sqrt(1-o.e*o.e)*std::sin(E);
 double w=o.peri*pi/180,n=o.node*pi/180,i=o.i*pi/180,u=x*std::cos(w)-y*std::sin(w),v=x*std::sin(w)+y*std::cos(w);
 return eclipticToWorld({u*std::cos(n)-v*std::cos(i)*std::sin(n),v*std::sin(i),-(u*std::sin(n)+v*std::cos(i)*std::cos(n))});
}
inline bool isMinor(Kind k){return k==Kind::asteroid||k==Kind::dwarf||k==Kind::comet;}
inline std::vector<MinorOrbit> loadMinor(const std::filesystem::path& path){
 std::ifstream f(path);if(!f)return {};std::string line;std::getline(f,line);if(!line.empty()&&line.back()=='\r')line.pop_back();
 if(line!="UA-MINOR-1")throw std::runtime_error("Minor body schema");
 std::vector<MinorOrbit> out;
 while(std::getline(f,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty())continue;
  std::istringstream s(line);MinorOrbit o{};std::string type;std::getline(s,o.id,'\t');std::getline(s,o.name,'\t');std::getline(s,type,'\t');
  if(type=="dwarf")o.kind=Kind::dwarf;else if(type=="asteroid")o.kind=Kind::asteroid;else if(type=="comet")o.kind=Kind::comet;else throw std::runtime_error("Minor kind");
  if(!(s>>o.epoch>>o.a>>o.e>>o.i>>o.node>>o.peri>>o.mean>>o.radiusKm)||o.id.empty()||o.name.empty()||!std::isfinite(o.epoch)||!std::isfinite(o.a)||!std::isfinite(o.e)||!std::isfinite(o.i)||!std::isfinite(o.node)||!std::isfinite(o.peri)||!std::isfinite(o.mean)||!std::isfinite(o.radiusKm)||o.a<=0||o.a>100000||o.e<0||o.e>=1||o.i<0||o.i>180||o.radiusKm<0||out.size()>=20000)throw std::runtime_error("Invalid minor orbit");
  out.push_back(std::move(o));
 }return out;
}
inline Object minorObject(const MinorOrbit& o,double jd){
 Object a;a.id=o.id;a.name=o.name;a.kind=o.kind;a.source="NASA/JPL SBDB";a.note="Osculating two-body orbit; approximate, no perturbations";a.position=minorPosition(o,jd);a.distancePc=a.position.length();a.radiusKm=o.radiusKm;
 if(a.kind==Kind::dwarf&&!(a.radiusKm>0.)){a.radiusKm=minorReferenceRadiusKm(minorDesignation(a));if(a.radiusKm>0.)a.note+="; mean radius fallback (SBDB diameter unavailable)";}
 auto visual=minorVisual(a);a.note+=visual.observedAxes?"; approximate observed-axis shape; surface may be illustrative":"; unmeasured shape and procedural surface";return a;
}
}
