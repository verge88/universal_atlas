#include "atlas/object_info.hpp"
#include "atlas/solar.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
static const InfoRow& row(const ObjectInfo& i,InfoTab t,const char* name){for(auto& r:i.page(t))if(r.label==name)return r;throw std::runtime_error(name);}
int main(){try{
 Object p;p.id="Test b";p.name=p.id;p.kind=Kind::exoplanet;p.source="NASA";p.orbitAu=1;p.radiusKm=6371;p.temperatureK=5772;p.hostRadiusKm=695700;
 auto i=catalogObjectInfo(p,1e-12);check(!i.synthetic&&i.landable&&row(i,InfoTab::physical,"Radius").origin==InfoOrigin::catalog,"catalog radius");check(row(i,InfoTab::physical,"Equilibrium temperature").origin==InfoOrigin::model,"model climate distinct");check(row(i,InfoTab::physical,"Mass").origin==InfoOrigin::unavailable,"no invented mass");
 p.source="NASA Exoplanet Archive PSCompPars";p.note="Host: fixture; mass (Earth): 2.5; period (days): 10";auto measured=catalogObjectInfo(p);check(row(measured,InfoTab::physical,"Mass").value=="2.5 M Earth"&&row(measured,InfoTab::physical,"Surface gravity*").origin==InfoOrigin::derived,"catalog best mass and qualified derivation");
 p.note="mass (Earth): unknown;";check(row(catalogObjectInfo(p),InfoTab::physical,"Mass").origin==InfoOrigin::unavailable,"unknown mass");
 p.radiusKm=0;check(row(catalogObjectInfo(p),InfoTab::physical,"Radius").origin==InfoOrigin::model,"assumed radius");p.source="Procedural / synthetic";check(catalogObjectInfo(p).synthetic,"synthetic identity");
 Object s;s.kind=Kind::star;s.hasProperMotion=true;s.pmraMasYr=0;s.pmdecMasYr=-4;auto star=catalogObjectInfo(s);check(row(star,InfoTab::orbit,"Proper motion RA").value=="0 mas/yr","measured zero");check(row(star,InfoTab::physical,"Temperature").origin==InfoOrigin::unavailable,"missing temperature");
 auto moon=solarObjectInfo(moonId,j2000);check(moon.landable&&row(moon,InfoTab::orbit,"Orbit parent").value=="Earth","moon parent");
 check(infoDistance(0)=="0 m"&&infoDistance(-1)=="Not available","distance formatting");
 for(auto size:{std::pair{700,480},std::pair{1920,1080}}){auto r=inspectorRect(size.first,size.second,true);check(r.x>=0&&r.y>=0&&r.x+r.w<size.first-154&&r.y+r.h<size.second&&r.contains(r.x,r.y)&&!r.contains(r.x+r.w,r.y),"panel bounds");}
 std::cout<<"Object inspector tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
