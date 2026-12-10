#pragma once
#include "atlas/core.hpp"
#include <algorithm>
namespace ua {
// Numerically stable ray/sphere intersection in sphere-radius units.
// Direction is normalized; all calculations on the CPU reference are double.
inline std::optional<double> traceSphere(Vec origin,Vec direction,Vec center,double radius){
 if(!(radius>0)||direction.length()==0)return {};
 Vec d=direction.unit(),q=(center-origin)/radius;double b=q.dot(d);
 Vec perpendicular=q-d*b;double h=1-perpendicular.dot(perpendicular);
 if(h<0)return {};double root=std::sqrt(h),t=b-root;
 if(t<=1e-6)t=b+root;
 if(t<=1e-6)return {};return t*radius;
}
inline double sphereSolidAngle(double radius,double distance){
 if(!(radius>0)||distance<=radius)return 0.;
 double s=radius/distance,s2=s*s;return 2*pi*s2/(1+std::sqrt(std::max(0.,1-s2)));
}
inline Vec averageSample(Vec previous,Vec sample,unsigned count){return previous+(sample-previous)/double(count+1);}
}
