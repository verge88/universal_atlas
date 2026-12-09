#include "atlas/body_visual.hpp"
#include <algorithm>
namespace ua {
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
