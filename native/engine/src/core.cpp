#include "atlas/core.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <cstdint>
#include <limits>
namespace ua {
Vec cartesian(double ra,double dec,double d){
 const double a=ra*pi/180,b=dec*pi/180;
 return {d*std::cos(b)*std::cos(a),d*std::sin(b),-d*std::cos(b)*std::sin(a)};
}
std::string lowercase(std::string s){for(char& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return s;}
const char* kindName(Kind k){
 static const char* names[]={"Stars","Exoplanets","Galaxies","Nebulae","Asteroids","Dwarf planets","Comets","Star clusters","Galaxy groups/clusters","Quasars","Pulsars","Black holes"};
 return names[int(k)];
}
std::vector<Object> loadCatalog(const std::filesystem::path& path,std::size_t limit){
 std::ifstream in(path);if(!in)throw std::runtime_error("Cannot open catalog: "+path.string());
 in.imbue(std::locale::classic());
 std::string line;if(!std::getline(in,line))throw std::runtime_error("Empty catalog");
 if(!line.empty()&&line.back()=='\r')line.pop_back();
 if(line!="UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote")throw std::runtime_error("Unsupported catalog schema");
 std::vector<Object> out;std::unordered_set<std::string> ids;
 auto number=[](const std::string& s){std::istringstream parser(s);parser.imbue(std::locale::classic());double n{};if(!(parser>>n)||parser.peek()!=std::char_traits<char>::eof()||!std::isfinite(n))throw std::runtime_error("Invalid numeric field");return n;};
 while(std::getline(in,line)){
  if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.empty())continue;
  std::vector<std::string> f;std::size_t at=0;
  while(true){auto end=line.find('\t',at);f.push_back(line.substr(at,end==std::string::npos?end:end-at));if(end==std::string::npos)break;at=end+1;}
  if(f.size()!=8)throw std::runtime_error("Malformed catalog line");
  Object o;o.id=f[0];o.name=f[1];o.source=f[6];o.note=f[7];
  if(f[2]=="star")o.kind=Kind::star;else if(f[2]=="planet")o.kind=Kind::exoplanet;else if(f[2]=="galaxy")o.kind=Kind::galaxy;else if(f[2]=="nebula")o.kind=Kind::nebula;else if(f[2]=="cluster")o.kind=Kind::cluster;else if(f[2]=="galaxy_cluster")o.kind=Kind::galaxyCluster;else if(f[2]=="quasar")o.kind=Kind::quasar;else if(f[2]=="pulsar")o.kind=Kind::pulsar;else if(f[2]=="black_hole")o.kind=Kind::blackHole;else throw std::runtime_error("Unknown object kind");
  o.ra=number(f[3]);o.dec=number(f[4]);o.distancePc=number(f[5]);
  if(o.id.empty()||o.name.empty()||o.ra<0||o.ra>360||o.dec<-90||o.dec>90||o.distancePc<0||!ids.insert(o.id).second)throw std::runtime_error("Invalid or duplicate catalog object");
  auto tag=[&](const char* key,double fallback){auto at=o.note.find(key);if(at==std::string::npos)return fallback;at+=std::string(key).size();auto end=o.note.find(';',at);try{return number(o.note.substr(at,end-at));}catch(const std::exception&){return fallback;}};
  double extent=tag("ExtentPc=",0),morph=tag("Morphology=",99);if(extent>0&&extent<=1e8)o.extentPc=extent;if(morph>=-6&&morph<=11)o.morphology=morph;
  if(o.kind==Kind::exoplanet){
   if(o.note.starts_with("Host: ")){auto end=o.note.find(';');o.hostName=o.note.substr(6,end==std::string::npos?end:end-6);}
   auto bounded=[&](const char* key,double lo,double hi,double fallback){double value=tag(key,fallback);return value>=lo&&value<=hi?value:fallback;};
   o.radiusKm=bounded("PlanetRadiusKm=",0,1e7,0);o.orbitAu=bounded("OrbitAu=",0,1e5,0);
   o.periodDays=bounded("PeriodDays=",0,1e9,0);o.eccentricity=bounded("Ecc=",0,.999999,-1);
   o.inclinationDeg=bounded("InclDeg=",0,180,-1);o.hostRadiusKm=bounded("HostRadiusKm=",0,1e10,0);
   o.temperatureK=bounded("HostTempK=",0,1e6,0);
  }
  if(o.kind==Kind::star){double l=tag("Lsun=",0),bv=tag("B-V=",99);if(l>0&&l<=1e8)o.luminositySolar=l;if(bv>=-.5&&bv<=3)o.colorIndex=bv;
   double m=tag("AppMag=",99),a=tag("AbsMag=",99),g=tag("BP-RP=",99);if(m>=-30&&m<=40)o.apparentMagnitude=m;if(a>=-30&&a<=40)o.absoluteMagnitude=a;if(g>=-1&&g<=8)o.gaiaColor=g;}
  const double nan=std::numeric_limits<double>::quiet_NaN();
  o.astrometryEpochYear=tag("Epoch=",2000.0);
  o.pmraMasYr=tag("PMRA=",nan);o.pmdecMasYr=tag("PMDEC=",nan);
  o.radialVelocityKmS=tag("RV=",nan);
  o.parallaxMas=tag("Parallax=",0.0);o.parallaxErrorMas=tag("ParallaxErr=",0.0);
  o.hasProperMotion=std::isfinite(o.pmraMasYr)&&std::isfinite(o.pmdecMasYr);
  o.hasRadialVelocity=std::isfinite(o.radialVelocityKmS);
  o.redshift=tag("z=",nan);o.redshiftError=tag("zerr=",nan);
  o.hasRedshift=o.kind==Kind::galaxy&&std::isfinite(o.redshift)&&o.redshift>=0;
  if(!std::isfinite(o.redshiftError)||o.redshiftError<0)o.redshiftError=0;
  o.position=cartesian(o.ra,o.dec,o.distancePc);out.push_back(std::move(o));
  if(out.size()>limit)throw std::runtime_error("Catalog safety limit exceeded");
 }
 if(out.empty())throw std::runtime_error("Catalog contains no objects");
 return out;
}
Object propagateAstrometry(const Object& source,double targetEpochYear){
 Object out=source;
 if((!source.hasProperMotion&&!source.hasRadialVelocity)||!std::isfinite(targetEpochYear)||
    !std::isfinite(source.astrometryEpochYear)||!std::isfinite(source.distancePc)||source.distancePc<=0)return out;
 const double dt=targetEpochYear-source.astrometryEpochYear;
 if(std::abs(dt)<1e-12)return out;
 const double ra=source.ra*pi/180.,dec=source.dec*pi/180.;
 const Vec radial=source.position.unit();
 const Vec east{-std::sin(ra),0.,-std::cos(ra)};
 const Vec north{-std::cos(ra)*std::sin(dec),std::cos(dec),std::sin(ra)*std::sin(dec)};
 constexpr double masToRad=pi/(180.*3600.*1000.);
 constexpr double pcKm=3.0856775814913673e13;
 constexpr double julianYearSeconds=31557600.;
 Vec velocity{};
 if(source.hasProperMotion)
  velocity=(east*(source.pmraMasYr*masToRad)+north*(source.pmdecMasYr*masToRad))*source.distancePc;
 if(source.hasRadialVelocity)
  velocity=velocity+radial*(source.radialVelocityKmS*julianYearSeconds/pcKm);
 const Vec position=source.position+velocity*dt;
 const double distance=position.length();
 if(!std::isfinite(distance)||distance<=0)return out;
 out.position=position;out.distancePc=distance;
 out.ra=std::atan2(-position.z,position.x)*180./pi;if(out.ra<0)out.ra+=360.;
 out.dec=std::asin(std::clamp(position.y/distance,-1.,1.))*180./pi;
 return out;
}
Vec galaxyRedshiftColor(const Object& galaxy){
 if(!galaxy.hasRedshift)return {.96,.59,.88};
 constexpr Vec stops[]={{.20,.48,.96},{.10,.82,.88},{.26,.86,.55},{.98,.70,.25},{.91,.27,.54}};
 const double t=std::clamp(std::log1p(galaxy.redshift)/std::log1p(2.0),0.,1.);
 const double scaled=t*4.;const int i=std::min(3,int(scaled));const double u=scaled-i;
 return stops[i]*(1.-u)+stops[i+1]*u;
}
Vec Camera::forward()const{return {std::cos(pitch)*std::sin(yaw),std::sin(pitch),std::cos(pitch)*std::cos(yaw)};}
Vec Camera::right()const{Vec f=forward(),r=f.cross({0,1,0}).unit(),u=r.cross(f).unit();return r*std::cos(roll)-u*std::sin(roll);}
Vec Camera::up()const{return right().cross(forward()).unit();}
void Camera::alignUp(Vec desired){roll=0;Vec f=forward(),p=desired-f*desired.dot(f);if(p.length()>1e-8)roll=std::atan2(p.dot(right()),p.dot(up()));}
void Camera::lookAt(Vec t){Vec d=(t-position).unit();if(d.length()==0)return;yaw=std::atan2(d.x,d.z);pitch=std::clamp(std::asin(std::clamp(d.y,-1.,1.)),-pi*.499,pi*.499);}
void Camera::turn(double dx,double dy){yaw=std::remainder(yaw-dx*.003,2*pi);pitch=std::clamp(pitch-dy*.003,-pi*.499,pi*.499);}
void Camera::move(double f,double r,double u,double dt,bool boost){
 Vec d=forward()*f+right()*r+up()*u;if(d.length()>0)position=position+d.unit()*speed*std::clamp(dt,0.,.1)*(boost?5.:1.);
}
std::optional<ScreenPoint> Camera::project(Vec p,double w,double h,double fov)const{
 const Vec d=p-position;const double z=d.dot(forward());if(z<=1e-16||!std::isfinite(z)||w<=0||h<=0)return {};
 const double k=h/(2*std::tan(fov*pi/360));return ScreenPoint{w*.5+k*d.dot(right())/z,h*.5-k*d.dot(up())/z,z};
}
bool visible(const Object& o,Mode m){
 if(m==Mode::universe)return true;
 if(m==Mode::local)return !extragalactic(o.kind)&&o.distancePc<=30;
 if(m==Mode::galactic)return !extragalactic(o.kind)&&o.distancePc<=100000;
 if(m==Mode::cosmic)return extragalactic(o.kind);
 return false;
}
static std::uint32_t hash(int x,int y,int z,unsigned seed){
 std::uint32_t h=std::uint32_t(x)*374761393u^std::uint32_t(y)*668265263u^std::uint32_t(z)*1442695041u^seed*1274126177u;
 h=(h^(h>>13))*1274126177u;return h^(h>>16);
}
static double noise(Vec p,unsigned seed){
 int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 auto s=[](double t){return t*t*(3-2*t);};double a=s(p.x-x),b=s(p.y-y),c=s(p.z-z);
 double n=0;for(int i=0;i<2;++i)for(int j=0;j<2;++j)for(int k=0;k<2;++k)n+=(i?a:1-a)*(j?b:1-b)*(k?c:1-c)*(double(hash(x+i,y+j,z+k,seed))/4294967295.*2-1);return n;
}
double terrainHeight(Vec d,unsigned seed){d=d.unit();double sum=0,a=1,f=3,n=0;for(int i=0;i<7;++i){sum+=a*noise(d*f,seed+unsigned(i)*997u);n+=a;f*=2.03;a*=.5;}double detail=0,weight=0;f=400;a=1;for(int i=0;i<9;++i){detail+=a*noise(d*f,seed+unsigned(i)*31337u+17u);weight+=a;f*=2.;a*=.5;}return .0058*sum/n+.0002*detail/weight;}
Vec terrainPoint(Vec d,unsigned seed){d=d.unit();return d*(1+terrainHeight(d,seed));}
}
