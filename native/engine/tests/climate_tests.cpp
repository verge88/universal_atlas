#include "atlas/climate.hpp"
#include "atlas/exo_surface.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 ExoSurface m;m.biome=ExoBiome::temperate;m.temperatureK=278;m.yearDays=365;m.seed=42;
 auto a=exoClimate(m,2451545.),b=exoClimate(m,2451545.),later=exoClimate(m,2451552.);
 check(a.enabled&&a.liquid&&a.storms[0].center.dot(b.storms[0].center)>.999999,"deterministic climate");
 check(a.storms[0].center.dot(later.storms[0].center)<.99,"storm motion");
 auto season=exoClimate(m,2451545.+m.yearDays*.5);check(std::abs(a.declination+season.declination)<1e-10,"opposite seasons");
 double rain=0,snow=0;for(int i=0;i<360;++i){Vec d=cartesian(i*137.5,-89.+178.*i/359.,1.);auto q=sampleClimate(a,d),z=sampleClimate(a,d,1000);
  check(q.temperatureK>=20&&q.humidity>=0&&q.humidity<=1&&q.cloud>=0&&q.cloud<=1&&q.rain>=0&&q.rain<=1&&q.snow>=0&&q.snow<=1&&q.wetness<=1&&q.snowCover<=1&&std::abs(q.wind.dot(d))<1e-9,"bounded tangent weather");
  check(z.temperatureK<=q.temperatureK,"lapse rate");rain=std::max(rain,q.rain);snow=std::max(snow,q.snow);
 }
 check(rain>.1&&snow>.1,"rain and snow on a wet world");
 auto seam1=sampleClimate(a,{-1,.1,1e-8}),seam2=sampleClimate(a,{-1,.1,-1e-8});check(std::abs(seam1.humidity-seam2.humidity)<1e-6,"continuous antimeridian");
 m.biome=ExoBiome::airless;auto dry=sampleClimate(exoClimate(m,2451545.),{1,0,0});check(dry.rain==0&&dry.snow==0&&dry.fog==0&&dry.wind.length()==0,"vacuum");
 std::cout<<"Climate and weather tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
