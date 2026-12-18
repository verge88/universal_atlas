#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <fstream>
namespace ua {
struct MinorVisual {
 Vec axes{1,1,1}; // x=long equatorial, y=polar, z=other equatorial
 Vec tint{.22,.21,.20}; // illustrative linear albedo
 double irregular=.10,periodHours=0.;
 const char* map=nullptr;
 int form=0; // 0 radial terrain, 1 equatorial ridge, 2 contact-binary proxy
 bool observedAxes=false;
};
inline unsigned minorDesignation(const Object& o){
 auto parse=[](std::string_view s){
  while(!s.empty()&&s.front()==' ')s.remove_prefix(1);
  if(!s.empty()&&s.front()=='(')s.remove_prefix(1);
  unsigned n=0;bool any=false;
  for(char c:s){if(c<'0'||c>'9')break;any=true;if(n>100000000u)return 0u;n=n*10u+unsigned(c-'0');}
  return any?n:0u;
 };
 if(unsigned n=parse(o.name);n)return n;
 if(o.id.starts_with("JPL ")){
  unsigned q=parse(std::string_view(o.id).substr(4));
  if(q>=20000000u&&q<21000000u)return q-20000000u;
  if(q>=2000000u&&q<3000000u)return q-2000000u;
  if(q>0&&q<=1000000u)return q;
 }
 return 0;
}
// Volume-equivalent mean radii used only when SBDB has no measured diameter.
// The maps and axis ratios remain separate visual data; these values set scale.
inline double minorReferenceRadiusKm(unsigned designation){
 switch(designation){
  case 1:return 469.7;       // Ceres
  case 134340:return 1188.3; // Pluto
  case 136108:return 798.0;  // Haumea
  case 136199:return 1163.0; // Eris
  case 136472:return 715.0;  // Makemake
  default:return 0.;
 }
}
inline bool hasObservedShape(unsigned n){switch(n){case 1:case 4:case 21:case 433:case 25143:case 101955:case 162173:case 216:case 1620:case 2063:case 4179:case 4769:case 6489:case 2100:case 4486:case 4660:case 54509:case 341843:return true;default:return false;}}
inline Vec normalizedAxes(double a,double b,double c){
 double r=std::cbrt(a*b*c);return {a/r,c/r,b/r};
}
inline MinorVisual minorVisual(const Object& o){
 auto known=[](double a,double b,double c,Vec tint,double irregular,double period,const char* map=nullptr,int form=0){
  return MinorVisual{normalizedAxes(a,b,c),tint,irregular,period,map,form,true};
 };
 switch(minorDesignation(o)){
  case 1:return known(965,961,891,{.10,.09,.08},.012,9.074,"ceres");
  case 134340:return known(2376,2376,2376,{.60,.45,.32},0.,153.3,"pluto");
  case 136108:return known(2322,1704,1026,{.72,.72,.69},0.,3.915,"haumea");
  case 136199:return known(2326,2326,2326,{.80,.82,.84},0.,0.,"eris");
  case 136472:return known(1430,1430,1430,{.60,.36,.25},0.,0.,"makemake");
  case 2:return known(582,556,500,{.12,.13,.14},.025,7.813);
  case 4:return known(569,555,453,{.32,.30,.27},.04,5.342,"vesta");
  case 21:return known(124,101,80,{.19,.17,.15},.10,8.168);
  case 243:return known(58,23,23,{.24,.21,.17},.10,4.633);
  case 253:return known(66,48,46,{.055,.052,.049},.13,417.7);
  case 433:return known(33,13,13,{.24,.21,.17},.13,5.270);
  case 2867:return known(6.8,5.7,4.4,{.40,.38,.34},.07,6.049);
  case 4179:return known(4.6,2.4,1.9,{.23,.20,.17},.12,0.,nullptr,2);
  case 25143:return known(.5,.3,.2,{.25,.22,.18},.10,12.13,nullptr,2);
  case 101955:return known(1.,1.,.8874,{.045,.044,.043},.05,4.276,"bennu",1);
  case 162173:return known(1.,1.,.9317,{.043,.042,.041},.05,7.63,nullptr,1);
 }
 if(o.kind==Kind::dwarf)return {{1,1,1},{.45,.42,.38},.005,0.,nullptr,0,false};
 std::uint32_t h=2166136261u;for(unsigned char c:o.id){h^=c;h*=16777619u;}
 double b=.72+.25*double(h&255u)/255.,c=.53+.30*double((h>>8)&255u)/255.;
 if(o.radiusKm>150.){b=.94;c=.88;}
 return {normalizedAxes(1.,b,c),o.kind==Kind::comet?Vec{.055,.05,.045}:Vec{.18,.17,.16},o.radiusKm>150.?.025:.12,0.,nullptr,0,false};
}
inline double minorBound(const MinorVisual& m){
 return std::max({m.axes.x,m.axes.y,m.axes.z})*(1.+m.irregular)*(m.form==1?1.12:1.);
}
// The imported shape can extend beyond its volume-equivalent sphere.
// Match the renderer's header checks, retaining the procedural bound if absent.
inline double minorApproachBound(const Object& o,const std::filesystem::path& shapes){
 double bound=minorBound(minorVisual(o));unsigned number=minorDesignation(o);
 if(!hasObservedShape(number))return bound;
 auto stem=std::to_string(number);std::ifstream header(shapes/(stem+".txt"));
 std::string magic;double scale=0.;int width=0,height=0;std::error_code ec;
 if(header>>magic>>scale>>width>>height&&magic=="UA-RADIAL-1"&&std::isfinite(scale)&&scale>=1.&&scale<=5.&&width==512&&height==256&&std::filesystem::is_regular_file(shapes/(stem+".png"),ec))
  bound=std::max(bound,scale);
 return bound;
}
}
