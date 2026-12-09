#pragma once
#include <algorithm>
#include <cmath>
namespace ua {
// CPU reference for the display transform and the isotropic microfacet lobe.
inline double filmic(double x){
 x=std::max(0.,x);return std::clamp(x*(2.51*x+.03)/(x*(2.43*x+.59)+.14),0.,1.);
}
inline double linearToSrgb(double x){x=std::clamp(x,0.,1.);return x<=.0031308?12.92*x:1.055*std::pow(x,1./2.4)-.055;}
inline double ggxDistribution(double nDotH,double roughness){
 double a=std::pow(std::clamp(roughness,.045,1.),2),a2=a*a,n=std::clamp(nDotH,0.,1.);
 double d=n*n*(a2-1)+1;return a2/(3.14159265358979323846*d*d);
}
}
