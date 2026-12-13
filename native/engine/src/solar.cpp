#include "atlas/solar.hpp"
#include <algorithm>
#include <stdexcept>
namespace ua {
// NASA/JPL approximate planetary elements, table 1, 1800-2050.
const std::array<Planet,8> planets={{
 {"Mercury",2439.7,0xb6aaa0,{.38709927,.20563593,7.00497902,252.25032350,77.45779628,48.33076593},{.00000037,.00001906,-.00594749,149472.67411175,.16047689,-.12534081}},
 {"Venus",6051.8,0xe7bd7e,{.72333566,.00677672,3.39467605,181.97909950,131.60246718,76.67984255},{.00000390,-.00004107,-.00078890,58517.81538729,.00268329,-.27769418}},
 {"Earth-Moon barycenter",6371,0x538ed4,{1.00000261,.01671123,-.00001531,100.46457166,102.93768193,0},{.00000562,-.00004392,-.01294668,35999.37244981,.32327364,0}},
 {"Mars",3389.5,0xd66f48,{1.52371034,.09339410,1.84969142,-4.55343205,-23.94362959,49.55953891},{.00001847,.00007882,-.00813131,19140.30268499,.44441088,-.29257343}},
 {"Jupiter",69911,0xcfa88a,{5.20288700,.04838624,1.30439695,34.39644051,14.72847983,100.47390909},{-.00011607,-.00013253,-.00183714,3034.74612775,.21252668,.20469106}},
 {"Saturn",58232,0xe2cc9c,{9.53667594,.05386179,2.48599187,49.95424423,92.59887831,113.66242448},{-.00125060,-.00050991,.00193609,1222.49362201,-.41897216,-.28867794}},
 {"Uranus",25362,0x8dd6df,{19.18916464,.04725744,.77263783,313.23810451,170.95427630,74.01692503},{-.00196176,-.00004397,-.00242939,428.48202785,.40805281,.04240589}},
 {"Neptune",24622,0x5577db,{30.06992276,.00859048,1.77004347,-55.12002969,44.96476227,131.78422574},{.00026291,.00005105,.00035372,218.45945325,-.32241464,-.00508664}}
}};
static std::array<double,6> elements(const Planet& p,double jd){
 if(!std::isfinite(jd)||jd<minJD||jd>maxJD)throw std::range_error("Outside JPL ephemeris interval");
 auto a=p.base;for(std::size_t i=0;i<6;++i)a[i]+=p.rate[i]*(jd-j2000)/36525;return a;
}
double kepler(double m,double e){
 if(!std::isfinite(m)||e<0||e>=1||!std::isfinite(e))throw std::range_error("Invalid orbit");
 double E=m;for(int i=0;i<50;++i){double d=(E-e*std::sin(E)-m)/(1-e*std::cos(E));E-=d;if(std::abs(d)<1e-13)return E;}throw std::runtime_error("Kepler solver failed");
}
Vec orbitPoint(const Planet& p,double jd,double E){
 const auto a=elements(p,jd);const double rad=pi/180,i=a[2]*rad,w=(a[4]-a[5])*rad,n=a[5]*rad;
 const double x=a[0]*(std::cos(E)-a[1]),y=a[0]*std::sqrt(1-a[1]*a[1])*std::sin(E);
 const double u=x*std::cos(w)-y*std::sin(w),v=x*std::sin(w)+y*std::cos(w);
 // J2000 ecliptic, right-handed display axes x, north, -y.
 return {u*std::cos(n)-v*std::cos(i)*std::sin(n),v*std::sin(i),-(u*std::sin(n)+v*std::cos(i)*std::cos(n))};
}
Vec planetPosition(const Planet& p,double jd){const auto a=elements(p,jd);return orbitPoint(p,jd,kepler(std::remainder((a[3]-a[4])*pi/180,2*pi),a[1]));}
Vec moonRelative(double jd){
 if(!std::isfinite(jd)||jd<minJD||jd>maxJD)throw std::range_error("Outside lunar model interval");
 // Low-precision mean elements at J2000, with apsidal and nodal precession.
 double d=jd-j2000,rad=pi/180;
 double L=(218.316+13.176396*d)*rad,M=(134.963+13.064993*d)*rad,N=(125.045-.0529538*d)*rad;
 double w=L-M-N,E=kepler(std::remainder(M,2*pi),.0549),a=384400./auKm,i=5.145*rad;
 double x=a*(std::cos(E)-.0549),y=a*std::sqrt(1-.0549*.0549)*std::sin(E);
 double u=x*std::cos(w)-y*std::sin(w),v=x*std::sin(w)+y*std::cos(w);
 return {u*std::cos(N)-v*std::cos(i)*std::sin(N),v*std::sin(i),-(u*std::sin(N)+v*std::cos(i)*std::cos(N))};
}
namespace {
struct Satellite {const char* name;int parent;double radius,a,e,phase,period,tilt;};
// JPL mean size and orbit parameters; fixed approximate orbital planes and phases,
// not precision ephemerides. Saturn plane matches the ring renderer.
constexpr Satellite satellites[]={
 {"Io",5,1821.49,421800,.004,20.,1.769137,3.13},
 {"Europa",5,1560.8,671100,.009,214.4,3.551181,3.13},
 {"Ganymede",5,2631.2,1070400,.001,221.6,7.154553,3.13},
 {"Callisto",5,2410.3,1882700,.007,80.3,16.689018,3.13},
 {"Enceladus",6,252.1,238400,.005,176.5,1.370218,26.73}
};
const Satellite& satellite(int id){if(id<firstOuterMoon||id>lastSolarBody)throw std::range_error("Satellite ID");return satellites[id-firstOuterMoon];}
}
int satelliteParent(int id){return id==moonId?3:satellite(id).parent;}
Vec satelliteRelative(int id,double jd){
 if(id==moonId)return moonRelative(jd);
 auto s=satellite(id);double a=s.a/auKm,rad=pi/180;
 double E=kepler(std::remainder((jd-j2000)*2*pi/s.period+s.phase*rad,2*pi),s.e);
 double x=a*(std::cos(E)-s.e),z=-a*std::sqrt(1-s.e*s.e)*std::sin(E);
 return {x*std::cos(s.tilt*rad),-x*std::sin(s.tilt*rad),z};
}
Vec solarBodyPosition(int id,double jd){
 if(id==0)return {};
 if(id>=firstOuterMoon)return solarBodyPosition(satelliteParent(id),jd)+satelliteRelative(id,jd);
 if(id==3||id==moonId){
  Vec bary=planetPosition(planets[2],jd),rel=moonRelative(jd);
  Vec earth=bary-rel/82.30056;return id==3?earth:earth+rel;
 }
 return planetPosition(planets.at(std::size_t(id-1)),jd);
}
SolarOrbitInfo solarOrbitInfo(int id,double jd){
 if(id==moonId)return {3,384400./auKm,.0549,5.145,27.321661};
 if(id>=firstOuterMoon){auto s=satellite(id);return {s.parent,s.a/auKm,s.e,s.tilt,s.period};}
 if(id<=0||id>8)return {};
 auto a=elements(planets.at(std::size_t(id-1)),jd);return {0,a[0],a[1],a[2],365.25*std::pow(a[0],1.5)};
}
double solarBodyRadius(int id){return id==0?695700:id==moonId?moonRadiusKm:id>=firstOuterMoon?satellite(id).radius:planets.at(std::size_t(id-1)).radiusKm;}
const char* solarBodyName(int id){return id==0?"Sun":id==moonId?"Moon":id==3?"Earth":id>=firstOuterMoon?satellite(id).name:planets.at(std::size_t(id-1)).name;}
}
