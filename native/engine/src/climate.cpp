#include "atlas/climate.hpp"
#include "atlas/exo_surface.hpp"
#include <algorithm>
namespace ua {
namespace {
double smooth(double a,double b,double v){double t=std::clamp((v-a)/(b-a),0.,1.);return t*t*(3.-2.*t);}
double random(unsigned seed){seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;seed*=0x846ca68bu;return double(seed^(seed>>16))/4294967296.;}
Vec direction(double longitude,double latitude){double c=std::cos(latitude);return {c*std::cos(longitude),std::sin(latitude),c*std::sin(longitude)};}
}
ClimateFrame exoClimate(const ExoSurface& m,double jd){
 ClimateFrame f;f.meanK=m.temperatureK;f.liquid=m.ocean();
 f.enabled=m.biome!=ExoBiome::airless&&m.biome!=ExoBiome::gas;
 if(!f.enabled)return f;
 const double days=std::isfinite(jd)?jd-2451545.:0.;
 double year=std::clamp(m.yearDays,1.,100000.),tilt=(5.+30.*random(m.seed+12))*pi/180.;
 f.phase=2*pi*std::remainder(days/year+random(m.seed+23),1.);
 f.declination=std::sin(tilt)*std::sin(f.phase);
 f.humidity=f.liquid?.68:m.biome==ExoBiome::ice?.28:m.biome==ExoBiome::desert?.12:.08;
 double drift=2*pi*std::remainder(days/32.+random(m.seed+73),1.);
 f.front=direction(drift,.32*std::sin(f.phase));
 for(int i=0;i<3;++i){
  double s=random(m.seed+unsigned(i)*97+101),period=13.+29.*s;
  double a=2*pi*std::remainder(days/period+random(m.seed+unsigned(i)*31+91),1.);
  double lat=(i==1?-.53:.42)+.23*std::sin(a*.0+drift+2*i);
  f.storms[i]={direction(a,lat),(.45+.45*s)*(.72+.28*std::sin(a+2*i))};
 }
 return f;
}
ClimateSample sampleClimate(const ClimateFrame& f,Vec d,double heightM){
 ClimateSample s;s.temperatureK=f.meanK;if(!f.enabled)return s;
 d=d.unit();if(d.length()==0)d={1,0,0};
 double lat=d.y-f.declination;
 s.temperatureK=std::clamp(f.meanK+18.-58.*lat*lat-.0045*std::max(0.,heightM),20.,3000.);
 double front=1.-smooth(.035,.22,std::abs(d.dot(f.front)-.16*std::sin(d.y*11.)));
 double storm=0.;Vec wind=Vec{0,1,0}.cross(d)*12.;
 for(const auto& v:f.storms){
  double near=smooth(.79,.995,d.dot(v.center))*v.strength;
  storm=std::max(storm,near);wind=wind+v.center.cross(d)*(110.*near*(v.center.y>=0?1.:-1.));
 }
 s.wind=wind-d*wind.dot(d);
 s.humidity=std::clamp(f.humidity-.19*std::abs(lat)+.24*front+.40*storm,0.,1.);
 s.cloud=std::clamp(.65*front+.95*storm+.35*s.humidity,0.,1.);
 double precip=f.liquid||f.meanK<240.?smooth(.54,.91,s.humidity+.28*storm+.12*front):0.;
 double snow=1.-smooth(268.,276.,s.temperatureK);
 s.rain=f.liquid?precip*(1.-snow):0.;s.snow=precip*snow;
 s.fog=smooth(.74,.97,s.humidity)*(.25+.75*precip);
 s.wetness=f.liquid?std::clamp(.55*s.rain+.35*s.humidity,0.,1.):0.;
 s.snowCover=std::clamp(snow*(.22+.78*s.humidity),0.,1.);
 if(!f.liquid&&f.meanK>=240.)s.snowCover=0.;
 return s;
}
}
