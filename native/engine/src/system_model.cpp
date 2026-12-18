#include "atlas/system_model.hpp"
#include "atlas/stellar.hpp"
#include "atlas/exoplanet.hpp"
#include <algorithm>
#include <limits>
namespace ua {
namespace {
std::uint64_t mix(std::uint64_t x){x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);}
struct Random{std::uint64_t state;double get(){state+=0x9e3779b97f4a7c15ULL;return double(mix(state)>>11)*0x1.0p-53;}};
std::uint64_t seed(const std::string& id){std::uint64_t s=0x9e3779b97f4a7c15ULL;for(unsigned char c:id)s=mix(s^c);return s;}
double massEarth(double r){return r<1.6?std::pow(r,3.2):r<4?2.1*std::pow(r,1.8):std::min(350.,.7*std::pow(r,2.7));}
}
double systemRadiusPc(const std::vector<Object>& objects,const std::vector<std::size_t>& ids){
 double a=0.;for(auto id:ids)if(id<objects.size())a=std::max(a,objects[id].orbitAu*(1.+std::clamp(objects[id].eccentricity,0.,.99))+(objects[id].localBody?objects[id].localBody->parentAu*1.8:0.));
 return std::max(1e-8,12.*a/pcAu);
}
bool retainSystem(Vec relative,double radiusPc,bool active){return radiusPc>0&&relative.length()<=radiusPc*(active?1.5:1.);}
std::string nearbySystem(const std::vector<SystemRegion>& systems,Vec observer,const std::string& previous){
 const SystemRegion* best=nullptr;double score=1.;
 for(auto& s:systems){double d=(observer-s.center).length();if(s.host==previous&&retainSystem(observer-s.center,s.radiusPc,true))return previous;
  if(s.radiusPc>0&&d/s.radiusPc<score){score=d/s.radiusPc;best=&s;}}
 return best?best->host:std::string{};
}
Vec modelOrbitPosition(const ModelOrbit& o,double jd,Vec hostDirection){
 if(!(o.aAu>0&&o.periodDays>0))return {};
 double mean=std::remainder(o.phase+2*pi*std::remainder(jd-j2000,o.periodDays)/o.periodDays,2*pi);
 double e=std::clamp(o.ecc,0.,.8),lo=-pi,hi=pi;
 for(int i=0;i<42;++i){double m=(lo+hi)*.5;if(m-e*std::sin(m)<mean)lo=m;else hi=m;}
 double E=(lo+hi)*.5,a=o.aAu/pcAu;
 Vec normal=hostDirection.unit();if(normal.length()==0)normal={0,0,1};
 Vec right=Vec{0,1,0}.cross(normal).unit();if(right.length()==0)right={1,0,0};
 Vec up=normal.cross(right).unit();
 return right*(a*(std::cos(E)-e))+(up*std::cos(o.inclination)+normal*std::sin(o.inclination))*(a*std::sqrt(1-e*e)*std::sin(E));
}
SystemModel modelSystem(const Object& host,const std::vector<Object>& planets){
 SystemModel s;Random r{seed(host.id)};
 s.ageGyr=.1+12.9*r.get();s.metallicity=-1.5+1.9*r.get();
 s.primaryMass=std::clamp(std::pow(std::max(.0001,host.luminositySolar),1./3.8),.08,30.);
 double outer=0.;for(auto& p:planets)outer=std::max(outer,p.orbitAu*(1.+std::clamp(p.eccentricity,0.,.8)));
 int n=r.get()<.35?(r.get()<.18?2:1):0;double a=std::max(20.,outer*12.);
 for(int i=0;i<n;++i){
  ModelCompanion c;c.star.id=host.id+" companion "+std::to_string(i+1);c.star.name=c.star.id;c.star.source="Procedural / synthetic";c.star.kind=Kind::star;
  double initial=.08+(std::max(.1,s.primaryMass)*1.3+.5)*r.get(),life=10.*std::pow(initial,-2.5);
  // Rare evolved companions use an independent progenitor sample.
  if(r.get()<.10){initial=1.5+27*r.get();life=10.*std::pow(initial,-2.5);}
  c.massSolar=initial;double rad=std::pow(initial,.8),lum=std::pow(initial,3.8),temp=solarTemperature*std::pow(lum/(rad*rad),.25);
  if(s.ageGyr>life){if(initial<8){c.remnant=StellarRemnant::whiteDwarf;c.massSolar=.6;rad=.012;temp=6500+14000*r.get();lum=rad*rad*std::pow(temp/solarTemperature,4);}
   else if(initial<20){c.remnant=StellarRemnant::neutronStar;c.massSolar=1.4;rad=12./solarRadiusKm;temp=100000;lum=rad*rad*std::pow(temp/solarTemperature,4);}
   else{c.remnant=StellarRemnant::blackHole;c.massSolar=6.;rad=2.953*c.massSolar/solarRadiusKm;lum=0.;temp=0.;c.star.kind=Kind::blackHole;}}
  c.star.radiusKm=rad*solarRadiusKm;c.star.luminositySolar=lum;c.star.temperatureK=temp;c.star.absoluteMagnitude=lum>0?4.83-2.5*std::log10(lum):99.;
  c.star.note=c.remnant==StellarRemnant::whiteDwarf?"Synthetic white dwarf":c.remnant==StellarRemnant::neutronStar?"Synthetic neutron star":c.remnant==StellarRemnant::blackHole?"Synthetic stellar black hole":"Synthetic companion star";
  double e=.15*r.get();c.orbit={a,e,365.25*std::sqrt(a*a*a/(s.primaryMass+c.massSolar)),2*pi*r.get(),.3*r.get()};s.companions.push_back(c);a*=12.;
 }
 for(auto& p:planets){if(p.orbitAu<=0)continue;Random q{seed(p.id)^0x4d4f4f4eULL};ModelPlanetDetail d;d.id=p.id;
  double radius=std::max(500.,p.radiusKm>0?p.radiusKm:6371.),er=radius/6371.;
  d.massEarth=massEarth(er);d.locked=p.periodDays>0&&p.orbitAu<.12*std::pow(s.primaryMass,.33);
  d.rotationDays=d.locked?p.periodDays:.2+2.8*q.get();d.tiltDeg=d.locked?0:45*q.get();
  double hill=p.orbitAu*(1.-std::clamp(p.eccentricity,0.,.8))*auKm*std::cbrt(d.massEarth/(3.*s.primaryMass*332946.));
  double limit=.25*hill,roche=2.8*radius;
  if(er>2.5&&q.get()<.65&&limit>3.5*radius){d.ringInnerKm=1.6*radius;d.ringOuterKm=std::min(3.2*radius,limit*.75);}
  int count=er>2.5?2+int(q.get()*5):q.get()<.48?1+int(q.get()*2):0;
  double moonA=std::max(roche*1.12,d.ringOuterKm*1.2);
  for(int j=0;j<count&&moonA<limit;++j){ModelMoon m;m.id=p.id+" M"+std::to_string(j+1);m.radiusKm=std::min(radius*.24,120.+1200*q.get());m.massEarth=.45*std::pow(m.radiusKm/6371.,3);
   m.orbit={moonA/auKm,.05*q.get(),365.25*std::sqrt(std::pow(moonA/auKm,3)/(d.massEarth/332946.)),2*pi*q.get(),.12*q.get()};d.moons.push_back(m);moonA*=2.6;}
  s.planets.push_back(std::move(d));
 }
 s.beltInnerAu=std::max(2.,outer*1.7);s.beltOuterAu=s.beltInnerAu*1.5;
 if(!s.companions.empty())s.beltOuterAu=std::min(s.beltOuterAu,s.companions[0].orbit.aAu*.18);
 if(s.beltOuterAu<=s.beltInnerAu)s.beltInnerAu=s.beltOuterAu=0.;
 if(s.companions.empty()){s.cometInnerAu=std::max(1000.,outer*30.);s.cometOuterAu=s.cometInnerAu*8.;}
 return s;
}

std::vector<Object> materializeSystem(const Object& host,const std::vector<Object>& planets){
 auto model=modelSystem(host,planets);std::vector<Object> out;
 auto body=[&](Object o,LocalBodyRole role,const ModelOrbit& orbit,const Object* parent=nullptr){
  o.name=o.id;o.source="Procedural / synthetic";o.hostName=host.id;o.position=host.position;o.distancePc=host.distancePc;o.ra=host.ra;o.dec=host.dec;
  o.orbitAu=orbit.aAu;o.periodDays=orbit.periodDays;o.eccentricity=orbit.ecc;o.inclinationDeg=orbit.inclination*180/pi;
  auto local=std::make_shared<LocalBodyOrbit>();local->role=role;local->phase=orbit.phase;
  if(parent){local->parentId=parent->id;local->parentAu=parent->orbitAu;local->parentPeriod=parent->periodDays;local->parentEcc=parent->eccentricity;local->parentIncl=parent->inclinationDeg;local->rotationDays=orbit.periodDays;o.rotationDays=orbit.periodDays;}
  if(role==LocalBodyRole::asteroid||role==LocalBodyRole::comet)o.rotationDays=.2+double(seed(o.id)%1000)/1000.;
  o.localBody=std::move(local);
  if(role!=LocalBodyRole::companion){o.hostRadiusKm=host.radiusKm;o.temperatureK=host.temperatureK;}
  out.push_back(std::move(o));
 };
 for(auto& c:model.companions)body(c.star,LocalBodyRole::companion,c.orbit);
 for(auto& detail:model.planets){
  auto p=std::find_if(planets.begin(),planets.end(),[&](const Object& o){return o.id==detail.id;});if(p==planets.end())continue;
  for(auto& m:detail.moons){Object o;o.id=m.id;o.kind=Kind::exoplanet;o.radiusKm=m.radiusKm;o.note="Synthetic natural satellite; landable.";body(o,LocalBodyRole::moon,m.orbit,&*p);}
 }
 Random r{seed(host.id)^0x42454c54ULL};
 // A bounded representative set, not a fully enumerated belt.
 if(model.beltOuterAu>model.beltInnerAu)for(int i=0;i<12;++i){
  Object o;o.id=host.id+" A"+std::to_string(i+1);o.kind=Kind::exoplanet;o.radiusKm=3.+85.*r.get()*r.get();o.note="Synthetic belt asteroid; spherical terrain approximation.";
  double a=model.beltInnerAu+(model.beltOuterAu-model.beltInnerAu)*r.get();
  body(o,LocalBodyRole::asteroid,{a,.09*r.get(),365.25*std::sqrt(a*a*a/model.primaryMass),2*pi*r.get(),.15*r.get()});
 }
 if(model.cometOuterAu>0)for(int i=0;i<3;++i){
  Object o;o.id=host.id+" C"+std::to_string(i+1);o.kind=Kind::exoplanet;o.radiusKm=2.+9.*r.get();o.note="Synthetic comet nucleus.";
  double a=std::max(8.,model.beltOuterAu*2.)*(1.+2.*r.get());
  body(o,LocalBodyRole::comet,{a,.55+.23*r.get(),365.25*std::sqrt(a*a*a/model.primaryMass),2*pi*r.get(),.9*r.get()});
 }
 return out;
}
double eclipseVisibility(Vec observer,Vec light,double lightRadius,Vec blocker,double blockerRadius){
 Vec l=light-observer,b=blocker-observer;double dl=l.length(),db=b.length();
 if(dl<=lightRadius||db<=blockerRadius||db>=dl||lightRadius<=0||blockerRadius<=0)return 1.;
 double a=std::asin(std::clamp(lightRadius/dl,0.,1.)),r=std::asin(std::clamp(blockerRadius/db,0.,1.));
 double d=std::acos(std::clamp(l.unit().dot(b.unit()),-1.,1.));
 if(d>=a+r)return 1.;if(d<=std::abs(a-r))return r>=a?0.:1.-r*r/(a*a);
 double x=std::clamp((d*d+a*a-r*r)/(2*d*a),-1.,1.),y=std::clamp((d*d+r*r-a*a)/(2*d*r),-1.,1.);
 double overlap=a*a*std::acos(x)+r*r*std::acos(y)-.5*std::sqrt(std::max(0.,(-d+a+r)*(d+a-r)*(d-a+r)*(d+a+r)));
 return std::clamp(1.-overlap/(pi*a*a),0.,1.);
}

SystemLight systemLight(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Object& target,double jd){
 SystemLight out;Vec p=exoplanetOffsetAt(target,jd);double radius=target.hostRadiusKm/(auKm*pcAu);
 for(auto i:ids){if(i>=objects.size())continue;const auto& o=objects[i];if(o.id==target.id)continue;Vec pos=exoplanetOffsetAt(o,jd);
  if(o.localBody&&o.localBody->role==LocalBodyRole::companion){
   double d=(pos-p).length()*pcAu;double flux=o.luminositySolar/std::max(1e-12,d*d);
   if(flux>out.secondaryFlux){out.secondaryFlux=flux;out.secondaryDirection=(pos-p).unit();}
  }
  out.primaryVisibility=std::min(out.primaryVisibility,eclipseVisibility(p,{},radius,pos,o.radiusKm/(auKm*pcAu)));
 }
 return out;
}
}
