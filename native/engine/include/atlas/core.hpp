#pragma once
#include <cmath>
#include <filesystem>
#include <optional>
#include <memory>
#include <string>
#include <vector>
namespace ua {
inline constexpr double pi=3.14159265358979323846, auKm=149597870.7, pcAu=206264.80624709636;
struct Vec {
 double x{},y{},z{};
 Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
 Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
 Vec operator*(double s)const{return {x*s,y*s,z*s};}
 Vec operator/(double s)const{return *this*(1/s);}
 double dot(Vec b)const{return x*b.x+y*b.y+z*b.z;}
 Vec cross(Vec b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
 double length()const{return std::hypot(x,y,z);}
 Vec unit()const{double n=length();return n>0?*this/n:Vec{};}
};
enum class Kind {star,exoplanet,galaxy,nebula,asteroid,dwarf,comet,cluster,galaxyCluster,quasar,pulsar,blackHole};
inline constexpr int kindCount=12;
inline bool extragalactic(Kind k){return k==Kind::galaxy||k==Kind::galaxyCluster||k==Kind::quasar;}
inline bool extendedObject(Kind k){return k==Kind::galaxy||k==Kind::galaxyCluster||k==Kind::nebula||k==Kind::cluster;}
const char* kindName(Kind k);
enum class LocalBodyRole {moon,companion,asteroid,comet};
struct LocalBodyOrbit {
 LocalBodyRole role{};
 std::string parentId;
 double phase{},parentAu{},parentPeriod{},parentEcc{},parentIncl{};
 double rotationDays{},tiltDeg{};
};
struct Object {
 std::string id,name,source,note;
 Kind kind{};
 double ra{},dec{},distancePc{};
 Vec position{};
 double luminositySolar=0; // HYG estimate; zero means unavailable
 double colorIndex=99; // B-V; 99 means unavailable
 double apparentMagnitude=99,absoluteMagnitude=99,gaiaColor=99;
 double radiusKm=0;
 double extentPc=0, morphology=99;
 std::shared_ptr<const LocalBodyOrbit> localBody;
 double modelPopulation=0; // aggregate visual proxy, never a physical star
 std::string hostName;
 double orbitAu=0,periodDays=0,eccentricity=-1,inclinationDeg=-1;
 double hostRadiusKm=0,temperatureK=0;
 double rotationDays=0,axialTiltDeg=0;
 double astrometryEpochYear=2000.0,pmraMasYr=0,pmdecMasYr=0,radialVelocityKmS=0;
 double parallaxMas=0,parallaxErrorMas=0;
 double redshift=0,redshiftError=0;
 bool hasProperMotion=false,hasRadialVelocity=false,hasRedshift=false;
};
inline bool isProcedural(const Object& o){return o.source=="Procedural / synthetic";}
Object propagateAstrometry(const Object& source,double targetEpochYear);
// Display-only redshift palette for observed galaxy markers (blue = low z, magenta = high z).
Vec galaxyRedshiftColor(const Object& galaxy);
Vec cartesian(double ra,double dec,double distance);
std::vector<Object> loadCatalog(const std::filesystem::path& path,std::size_t limit=5000000);
std::string lowercase(std::string s);
struct ScreenPoint { double x,y,depth; };
struct Camera {
 Vec position{};
 double yaw{},pitch{},speed=1,roll=0;
 Vec forward()const;
 Vec right()const;
 Vec up()const;
 void lookAt(Vec target);
 void alignUp(Vec desired);
 void turn(double dx,double dy);
 void move(double f,double r,double u,double dt,bool boost);
 std::optional<ScreenPoint> project(Vec p,double width,double height,double fov=60)const;
};
enum class Mode {solar,local,galactic,cosmic,terrain,universe};
bool visible(const Object& o,Mode mode);
double terrainHeight(Vec direction,unsigned seed);
Vec terrainPoint(Vec direction,unsigned seed);
}
