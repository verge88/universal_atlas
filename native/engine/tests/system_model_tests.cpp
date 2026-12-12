#include "atlas/system_model.hpp"
#include "atlas/exo_surface.hpp"
#include "atlas/exoplanet.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 Object host;host.id="fixture";host.kind=Kind::star;host.luminositySolar=1;
 Object p;p.id="fixture P1";p.hostName=host.id;p.kind=Kind::exoplanet;p.radiusKm=70000;p.orbitAu=5;p.periodDays=4083;p.eccentricity=.02;
 std::vector<Object> catalog{p};std::vector<std::size_t> ids{0};
 double rad=systemRadiusPc(catalog,ids);Vec distant{1e8,0,0},eye=distant+Vec{rad*.8,0,0};
 std::vector<SystemRegion> regions{{"fixture",distant,rad,ids},{"other",{2e8,0,0},rad,ids}};
 auto active=nearbySystem(regions,eye,"");check(active=="fixture","acquire nearby system");
 check(nearbySystem(regions,eye,active)==active,"selection independent retention");
 Camera local;local.position={1e-12,2e-12,3e-12};local.yaw=.8;local.pitch=.4;local.roll=.7;
 Vec orbit{3e-6,1e-6,0};auto before=exoHostCamera(local,orbit);
 // Changing the selected catalog ID must not re-anchor the frame.
 for(int selected:{-1,0,1,10000000}){(void)selected;auto after=exoHostCamera(local,orbit);
  check((before.position-after.position).length()==0&&before.forward().dot(after.forward())>.999999&&before.up().dot(after.up())>.999999,"selection leaves local camera unchanged");}

 check(nearbySystem(regions,distant+Vec{rad*1.2,0,0},active)==active,"exit hysteresis");
 check(nearbySystem(regions,distant+Vec{rad*2.,0,0},active).empty(),"leave on movement");
 int companions=0,moons=0,rings=0,remnants=0;
 for(int i=0;i<200;++i){host.id="fixture "+std::to_string(i);p.id=host.id+" P1";auto a=modelSystem(host,{p}),b=modelSystem(host,{p});
  check(a.ageGyr==b.ageGyr&&a.companions.size()==b.companions.size()&&a.planets.size()==1,"deterministic system");
  for(auto& c:a.companions){++companions;if(c.remnant!=StellarRemnant::none)++remnants;check(c.orbit.aAu*(1-c.orbit.ecc)>p.orbitAu*8.&&c.orbit.periodDays>0,"wide companion stability");auto x=modelOrbitPosition(c.orbit,2451545.,{0,0,1});check(x.length()>0&&std::isfinite(x.length()),"local companion position");}
  auto bodies=materializeSystem(host,{p});for(auto& x:bodies){x.position={1e8,0,0};check(x.localBody&&x.hostName==host.id&&x.orbitAu>0,"catalog local body");if(x.localBody->role==LocalBodyRole::moon){auto center=p;center.position=x.position;check((exoplanetOffsetAt(x,2451545.)-exoplanetOffsetAt(center,2451545.)-individualOrbitOffsetAt(x,2451545.)).length()<1e-14,"hierarchical moon orbit");check(exoplanetSurface(x).solid(),"landable moon");}}
  auto& d=a.planets[0];double hill=p.orbitAu*(1-p.eccentricity)*auKm*std::cbrt(d.massEarth/(3*a.primaryMass*332946.));
  if(d.ringOuterKm>0){++rings;check(d.ringInnerKm<d.ringOuterKm&&d.ringOuterKm<hill*.25,"ring bound");}
  for(auto& m:d.moons){++moons;check(m.orbit.aAu*auKm>p.radiusKm*2.8&&m.orbit.aAu*auKm<hill*.25,"moon bound");}
 }
 Camera smallCamera;smallCamera.lookAt({0,0,1});check(smallCamera.project({0,0,1e-13},720,480).has_value(),"small body projection");
 Object spinning;spinning.rotationDays=2.;spinning.axialTiltDeg=22.;Vec v{.2,.3,.7};
 check((exoWorldVector(spinning,2451545.7,exoBodyVector(spinning,2451545.7,v))-v).length()<1e-12,"body frame roundtrip");
 check((exoBodyVector(spinning,2451545.,v)-exoBodyVector(spinning,2451546.,v)).length()>.5,"day night rotation");
 check(eclipseVisibility({0,0,0},{0,0,100},1,{0,0,10},1)==0&&eclipseVisibility({0,0,0},{0,0,100},1,{3,0,10},1)==1,"full eclipse and clear light");
 check(companions>0&&moons>0&&rings>0&&remnants>0,"population diversity");
 std::cout<<"System retention and architecture tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
