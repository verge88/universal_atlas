#include "atlas/universe.hpp"
#include <algorithm>
#include <stdexcept>
namespace ua {
Vec eclipticToWorld(Vec a){const double c=std::cos(obliquity),s=std::sin(obliquity);return Vec{a.x,a.y*c-a.z*s,a.y*s+a.z*c}/pcAu;}
Vec worldToEcliptic(Vec p){const double c=std::cos(obliquity),s=std::sin(obliquity);return Vec{p.x,p.y*c+p.z*s,-p.y*s+p.z*c}*pcAu;}
double presetDistance(int p){switch(p){case 1:return 35/pcAu;case 2:return 35;case 3:return 2500;case 4:return 2e9;case 8:return 1.45e10;default:throw std::range_error("Invalid scale preset");}}
bool solarDetail(Vec observer){return observer.length()<500/pcAu;}
void Flight::start(const Camera& cam,Vec destination,Vec lookTarget,double speed,double seconds){
 from=cam.position;to=destination;target=lookTarget;elapsed=0;duration=std::max(.01,seconds);finalSpeed=speed;active=true;
}
void Flight::advance(Camera& cam,double dt){
 if(!active)return;
 elapsed=std::min(duration,elapsed+std::clamp(dt,0.,.1));
 double t=elapsed/duration;
 // Ease progress; logarithmic remaining distance resolves the last few AU even from gigaparsecs.
 const double d=(from-to).length(), scale=std::max(1e-12,(to-target).length());
 const double q=d/scale, smooth=t*t*(3-2*t);
 double remaining=q>1e-8?std::expm1(std::log1p(q)*(1-smooth))/q:1-smooth;
 cam.position=to+(from-to)*remaining;cam.lookAt(target);
 if(elapsed>=duration){cam.position=to;cam.lookAt(target);cam.speed=finalSpeed;active=false;}
}
}
