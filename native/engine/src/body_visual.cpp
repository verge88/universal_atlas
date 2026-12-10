#include "atlas/body_visual.hpp"
#include "atlas/universe.hpp"
#include "atlas/solar.hpp"
#include <algorithm>
namespace ua {
double bodySpin(int id,double jd){
 if(id>=moonId&&id<=lastSolarBody){Vec toEarth=satelliteRelative(id,jd)*-1;return std::atan2(toEarth.z,toEarth.x)/(2*pi);}
 constexpr double periods[]={25.38,58.646,-243.025,.99726968,1.025957,.41354,.444,-.718,.671};
 return id>=0&&id<9?std::remainder((jd-2451545.)/periods[id],1.):0.;
}
Vec spinVector(Vec p,double turns){double a=turns*2*pi,c=std::cos(a),s=std::sin(a);return {p.x*c+p.z*s,p.y,-p.x*s+p.z*c};}
Vec worldToBody(Vec p,int id,double jd){return spinVector(worldToEcliptic(p)*pcAu,id>=0?bodySpin(id,jd):0.);}
Vec bodyToWorld(Vec p,int id,double jd){return eclipticToWorld(spinVector(p,-bodySpin(id,jd))/pcAu);}
std::optional<double> approachFraction(Vec from,Vec to,double radius){
 if(!(radius>0))return {};
 Vec p=from/radius,d=(to-from)/radius;
 if(p.length()<=1)return 0.;
 double a=d.dot(d);if(a<=0||!std::isfinite(a))return {};
 // Closest point on the infinite line, then first entry along the segment.
 double mid=-p.dot(d)/a;
 if(mid<=0)return {};
 Vec closest=p+d*mid;double h=1-closest.dot(closest);
 if(h<0)return {};
 double t=mid-std::sqrt(h/a);
 if(t<0||t>1)return {};return t;
}
double bodyFocusDistance(double r){return r*4/(auKm*pcAu);}
std::optional<BodyBounds> bodyBounds(Vec c,double r,double w,double h){
 if(!(r>0&&w>0&&h>0)||c.z+r<=0)return {};
 if(c.z<=r)return BodyBounds{0,0,w,h};
 const double focal=h/(2*std::tan(pi/6));
 // Conservative projection of the bounding cube, including off-screen centers.
 auto interval=[&](double v){double a=(v-r)/(c.z-r),b=(v-r)/(c.z+r),d=(v+r)/(c.z-r),e=(v+r)/(c.z+r);return std::pair{std::min({a,b,d,e}),std::max({a,b,d,e})};};
 auto [lx,hx]=interval(c.x);auto [ly,hy]=interval(c.y);
 BodyBounds b{std::max(0.,w/2+lx*focal-2),std::max(0.,h/2-hy*focal-2),std::min(w,w/2+hx*focal+2),std::min(h,h/2-ly*focal+2)};
 if(b.x1<=b.x0||b.y1<=b.y0)return {};return b;
}
}
