#include "atlas/object_info.hpp"
#include "atlas/exo_surface.hpp"
#include "atlas/stellar.hpp"
#include "atlas/solar.hpp"
#include <algorithm>
#include <iomanip>
#include <locale>
#include <sstream>
namespace ua {
namespace {
using T=InfoTab;using O=InfoOrigin;
void add(ObjectInfo& i,T t,std::string k,std::string v,O o=O::catalog){i.page(t).push_back({std::move(k),std::move(v),o});}
void number(ObjectInfo& i,T t,const char* k,double v,bool valid,const char* unit,O o,int precision=4){
 if(!valid||!std::isfinite(v))add(i,t,k,"Not available",O::unavailable);
 else add(i,t,k,infoNumber(v,precision)+(unit[0]?" ":"")+unit,o);
}
std::optional<double> catalogMass(const Object& o){
 if(o.source!="NASA Exoplanet Archive PSCompPars")return {};
 const std::string tag="mass (Earth): ";auto at=o.note.find(tag);if(at==std::string::npos)return {};
 at+=tag.size();auto value=o.note.substr(at,o.note.find(';',at)-at);
 try{std::size_t end=0;double v=std::stod(value,&end);if(end==value.size()&&std::isfinite(v)&&v>0)return v;}catch(const std::exception&){}
 return {};
}
void orbitRows(ObjectInfo& i,const Object& o,O origin){
 if(!o.hostName.empty())add(i,T::orbit,"Primary star",o.hostName,origin);
 if(o.localBody&&!o.localBody->parentId.empty())add(i,T::orbit,"Orbit parent",o.localBody->parentId,O::model);
 number(i,T::orbit,"Semi-major axis",o.orbitAu,o.orbitAu>0,"AU",origin);
 number(i,T::orbit,"Orbital period",o.periodDays,o.periodDays>0,"days",origin);
 number(i,T::orbit,"Eccentricity",o.eccentricity,o.eccentricity>=0&&o.eccentricity<1,"",origin);
 number(i,T::orbit,"Inclination",o.inclinationDeg,o.inclinationDeg>=0,"deg",origin);
 if(o.orbitAu>0&&o.eccentricity>=0&&o.eccentricity<1){
  number(i,T::orbit,"Periapsis",o.orbitAu*(1-o.eccentricity),true,"AU",O::derived);
  number(i,T::orbit,"Apoapsis",o.orbitAu*(1+o.eccentricity),true,"AU",O::derived);
 }
 if(o.rotationDays>0){number(i,T::physical,"Rotation period",o.rotationDays,true,"days",O::model);number(i,T::physical,"Axial tilt",o.axialTiltDeg,true,"deg",O::model);}
}
}
const char* infoOriginName(InfoOrigin o){switch(o){case O::catalog:return "CAT";case O::model:return "MODEL";case O::derived:return "CALC";case O::reference:return "REF";case O::unavailable:return "--";}return "--";}
std::string infoNumber(double value,int precision){if(!std::isfinite(value))return "Not available";std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(precision)<<value;return s.str();}
std::string infoDistance(double pc){
 if(!std::isfinite(pc)||pc<0)return "Not available";
 double km=pc*pcAu*auKm;
 if(km<1.)return infoNumber(km*1000.)+" m";
 if(km<1e6)return infoNumber(km)+" km";
 if(pc<.01)return infoNumber(pc*pcAu)+" AU";
 if(pc<1000.)return infoNumber(pc)+" pc";
 if(pc<1e6)return infoNumber(pc/1000.)+" kpc";
 if(pc<1e9)return infoNumber(pc/1e6)+" Mpc";
 return infoNumber(pc/1e9)+" Gpc";
}
std::string infoType(const Object& o){
 if(o.localBody)switch(o.localBody->role){case LocalBodyRole::moon:return "Natural satellite";case LocalBodyRole::asteroid:return "Asteroid";case LocalBodyRole::comet:return "Comet nucleus";case LocalBodyRole::companion:return o.kind==Kind::blackHole?"Black hole companion":"Stellar companion";}
 return kindName(o.kind);
}
ObjectInfo catalogObjectInfo(const Object& o,std::optional<double> observer){
 ObjectInfo i;i.title=o.name.empty()?o.id:o.name;i.id=o.id;i.source=o.source;i.type=infoType(o);i.synthetic=isProcedural(o);
 O origin=i.synthetic?O::model:O::catalog;
 add(i,T::overview,"Object class",i.type,origin);
 if(observer)add(i,T::overview,"From camera",infoDistance(*observer),O::derived);
 add(i,T::overview,extragalactic(o.kind)?"Catalog distance":o.kind==Kind::exoplanet||o.localBody?"Host distance from Sun":"Distance from Sun",infoDistance(o.distancePc),origin);
 if(o.distancePc>0)number(i,T::overview,"Distance in light-years",o.distancePc*3.2615638,true,"ly",O::derived);
 if(!o.hostName.empty())add(i,T::overview,"System",o.hostName,origin);
 if(o.kind==Kind::exoplanet){
  auto m=exoplanetSurface(o);i.landable=m.solid()&&o.orbitAu>0;
  add(i,T::overview,"Surface class",exoBiomeName(m.biome),O::model);
  add(i,T::overview,"Landing",!m.solid()?"No solid surface":o.orbitAu<=0?"Orbital position unknown":"Solid model surface",O::model);
  number(i,T::physical,"Radius",m.radiusM/1000.,true,"km",m.radiusAssumed?O::model:origin);
  number(i,T::physical,"Earth radii",m.radiusM/6371000.,true,"R Earth",m.radiusAssumed?O::model:O::derived);
  number(i,T::physical,"Surface area",4*pi*std::pow(m.radiusM/1000.,2),true,"km2",O::derived);
  add(i,T::physical,"Radius basis",m.radiusAssumed?"Assumed Earth radius":i.synthetic?"Procedural radius":"Catalog radius",m.radiusAssumed?O::model:origin);
  number(i,T::physical,"Equilibrium temperature",m.temperatureK,true,"K",O::model);
  number(i,T::physical,"Stellar irradiance",m.irradiance,true,"S Earth",O::model);
  add(i,T::physical,"Temperature basis",m.temperatureAssumed?"Seeded fallback":"Albedo 0.3; no greenhouse",O::model);
  add(i,T::physical,"Atmosphere",m.hasAtmosphere()?"Illustrative atmosphere":"None in model",O::model);
  add(i,T::physical,"Liquid water",m.ocean()?"Included in model":"Not modeled",O::model);
  auto mass=catalogMass(o);
  number(i,T::physical,"Mass",mass.value_or(0),mass.has_value(),"M Earth",origin);
  if(mass){
   add(i,T::physical,"Mass basis","NASA best mass estimate; may be minimum mass",O::reference);
   if(!m.radiusAssumed){
    double r=m.radiusM/6371000.;
    number(i,T::physical,"Surface gravity*",9.80665*(*mass)/(r*r),true,"m/s2",O::derived);
    number(i,T::physical,"Mean density*",5.514*(*mass)/(r*r*r),true,"g/cm3",O::derived);
    number(i,T::physical,"Escape velocity*",11.186*std::sqrt(*mass/r),true,"km/s",O::derived);
    add(i,T::physical,"*Assumption","Treats best mass as true mass; spherical body",O::derived);
   }
  }else number(i,T::physical,"Surface gravity",0,false,"",origin);
  number(i,T::overview,"Radius",m.radiusM/1000.,true,"km",m.radiusAssumed?O::model:origin);
  number(i,T::overview,"Model temperature",m.temperatureK,true,"K",O::model);
  number(i,T::orbit,"Host temperature",o.temperatureK,o.temperatureK>0,"K",origin);
  number(i,T::orbit,"Host radius",o.hostRadiusKm/solarRadiusKm,o.hostRadiusKm>0,"R Sun",origin);
  add(i,T::orbit,"Phase","Illustrative; not transit ephemeris",O::model);
  orbitRows(i,o,origin);
 }else if(o.kind==Kind::star){
  double temp=stellarTemperature(o),radius=estimatedRadiusPc(o)*auKm*pcAu;
  number(i,T::overview,"Temperature",temp,temp>0,"K",i.synthetic?O::model:o.temperatureK>0?origin:O::derived);
  number(i,T::overview,"Luminosity",o.luminositySolar,o.luminositySolar>0,"L Sun",origin);
  number(i,T::physical,"Temperature",temp,temp>0,"K",i.synthetic?O::model:o.temperatureK>0?origin:O::derived);
  number(i,T::physical,"Radius",radius,radius>0,"km",i.synthetic?O::model:o.radiusKm>0?origin:O::derived);
  number(i,T::physical,"Solar radii",radius/solarRadiusKm,radius>0,"R Sun",O::derived);
  number(i,T::physical,"Luminosity",o.luminositySolar,o.luminositySolar>0,"L Sun",origin);
  number(i,T::physical,"Absolute magnitude",absoluteDisplayMagnitude(o),absoluteDisplayMagnitude(o)<90,"mag",o.absoluteMagnitude<90?origin:O::derived);
  number(i,T::physical,"Catalog magnitude",o.apparentMagnitude,o.apparentMagnitude<90,"mag",origin);
  number(i,T::physical,"B-V color",o.colorIndex,o.colorIndex<90,"mag",origin);
  number(i,T::physical,"Gaia BP-RP",o.gaiaColor,o.gaiaColor<90,"mag",origin);
  if(observer&&*observer>0&&o.luminositySolar>0)number(i,T::physical,"Flux at camera",stellarIrradiance(o.luminositySolar,*observer),true,"W/m2",O::derived);
  if(o.localBody)orbitRows(i,o,origin);
 }else{
  number(i,T::physical,"Radius",o.radiusKm,o.radiusKm>0,"km",origin);
  if(extendedObject(o.kind))number(i,T::physical,"Catalog extent",o.extentPc,o.extentPc>0,"pc",origin);
  if(o.kind==Kind::galaxy)number(i,T::physical,"Morphology index",o.morphology,o.morphology!=99,"",origin);
  if(extragalactic(o.kind)){
   number(i,T::physical,"Redshift z",o.redshift,o.hasRedshift,"",origin);
   number(i,T::physical,"Redshift uncertainty",o.redshiftError,o.hasRedshift&&o.redshiftError>0,"",origin);
  }
  if(o.orbitAu>0||o.localBody)orbitRows(i,o,origin);
 }
 add(i,T::orbit,"Coordinate frame",o.localBody||o.kind==Kind::exoplanet?"Host equatorial catalog position":"Catalog equatorial position",origin);
 if(o.kind==Kind::asteroid||o.kind==Kind::dwarf||o.kind==Kind::comet){
  double dist=o.position.length(),ra=std::atan2(-o.position.z,o.position.x)*180/pi;
  number(i,T::orbit,"Right ascension",ra<0?ra+360:ra,dist>0,"deg",O::derived);
  number(i,T::orbit,"Declination",dist>0?std::asin(std::clamp(o.position.y/dist,-1.,1.))*180/pi:0,dist>0,"deg",O::derived);
 }else{
  number(i,T::orbit,"Right ascension",o.ra,true,"deg",origin);
  number(i,T::orbit,"Declination",o.dec,true,"deg",origin);
 }
 if(o.kind==Kind::star){
  number(i,T::orbit,"Astrometry epoch",o.astrometryEpochYear,o.hasProperMotion||o.hasRadialVelocity||o.parallaxMas>0,"year",origin);
  number(i,T::orbit,"Parallax",o.parallaxMas,o.parallaxMas>0,"mas",origin);
  number(i,T::orbit,"Parallax uncertainty",o.parallaxErrorMas,o.parallaxErrorMas>0,"mas",origin);
  number(i,T::orbit,"Proper motion RA",o.pmraMasYr,o.hasProperMotion,"mas/yr",origin);
  number(i,T::orbit,"Proper motion Dec",o.pmdecMasYr,o.hasProperMotion,"mas/yr",origin);
  number(i,T::orbit,"Radial velocity",o.radialVelocityKmS,o.hasRadialVelocity,"km/s",origin);
 }
 add(i,T::source,"Legend","CAT catalog | MODEL synthetic/assumed | CALC derived | REF reference | -- unavailable",O::reference);
 add(i,T::source,"Catalog ID",o.id,origin);add(i,T::source,"Source",o.source.empty()?"Not available":o.source,origin);
 add(i,T::source,"Data status",i.synthetic?"Fictional object, deterministic model":"Catalog entry; rendered appearance may be synthetic",i.synthetic?O::model:O::reference);
 if(o.modelPopulation>0)number(i,T::source,"Represented population",o.modelPopulation,true,"stars",O::model);
 if(!o.note.empty())add(i,T::source,"Catalog notes",o.note,origin);
 if(o.kind==Kind::exoplanet)add(i,T::source,"Surface disclaimer","Climate, oceans, atmosphere and geology are illustrative, not observations.",O::model);
 return i;
}
ObjectInfo solarObjectInfo(int id,double jd,std::optional<double> observer){
 ObjectInfo i;i.title=i.id=solarBodyName(id);i.type=id==0?"Star":id>=moonId?"Natural satellite":"Planet";i.source="Solar System / JPL approximate ephemerides";i.landable=isLandable(id);
 add(i,T::overview,"Object class",i.type,O::reference);
 if(observer)add(i,T::overview,"From camera",infoDistance(*observer),O::derived);
 add(i,T::overview,"Distance from Sun",infoDistance(solarBodyPosition(id,jd).length()/pcAu),O::derived);
 add(i,T::overview,"Landing",i.landable?"Available":"No solid landing surface",O::reference);
 double radius=solarBodyRadius(id);number(i,T::physical,"Mean radius",radius,true,"km",O::reference);
 number(i,T::physical,"Diameter",radius*2,true,"km",O::derived);
 number(i,T::physical,"Earth radii",radius/6371.,true,"R Earth",O::derived);
 number(i,T::physical,"Surface area",4*pi*radius*radius,true,"km2",O::derived);
 if(id==0){number(i,T::physical,"Temperature",solarTemperature,true,"K",O::reference);number(i,T::physical,"Luminosity",1,true,"L Sun",O::reference);}
 else{auto e=solarOrbitInfo(id,jd);add(i,T::orbit,"Orbit parent",solarBodyName(e.parent),O::reference);number(i,T::orbit,"Semi-major axis",e.aAu,true,"AU",O::reference);number(i,T::orbit,"Eccentricity",e.e,true,"",O::reference);number(i,T::orbit,"Inclination",e.inclination,true,"deg",O::reference);number(i,T::orbit,"Period",e.periodDays,true,"days",O::derived);add(i,T::orbit,"Current epoch JD",infoNumber(jd,10),O::derived);}
 add(i,T::source,"Legend","CAT catalog | MODEL synthetic/assumed | CALC derived | REF reference | -- unavailable",O::reference);
 add(i,T::source,"Source",i.source,O::reference);add(i,T::source,"Ephemerides","Approximate planetary elements 1800-2050; satellite phases are illustrative.",O::reference);add(i,T::source,"Surface","Mapped color where available; relief may be synthetic.",O::model);
 return i;
}
}
