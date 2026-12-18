#include "atlas/atmosphere.hpp"
#include <algorithm>
#include <stdexcept>
namespace ua {
Atmosphere atmospherePreset(int kind){
 switch(kind){
 case 0:return {{12,27,62},18,.004,.0015,.045,true,true};
 case 10: case 11: case 12: case 13: case 14:
 case 9:
 case 1:return {{0,0,0},0,.004,.0015,.025,false,false}; // Mercury
 case 2:return {{34,22,10},55,.006,.003,.055,true,false}; // Venus, illustrative
 case 3:return {{12,27,62},18,.004,.0015,.045,true,true}; // Earth-like
 case 4:return {{17,10,5},22,.003,.0015,.03,false,false}; // Mars, illustrative
 case 15:return {{0,0,0},0,.004,.0015,.025,false,false};
 case 16:return {{17,10,5},12,.003,.0015,.03,false,false};
 case 17:return {{12,27,62},18,.004,.0015,.045,true,true};
 case 18:return {{8,18,37},8,.003,.001,.025,false,false};
 case 19:return {{34,12,4},30,.004,.002,.045,true,false};
 case 20:return {{30,25,18},55,.007,.003,.08,true,false};
 default:throw std::range_error("Atmosphere profile");
 }
}
Vec sunDirection(double a){return {std::cos(a)*std::cos(.3),std::sin(.3),std::sin(a)*std::cos(.3)};}
double rayleighPhase(double mu){return 3*(1+mu*mu)/(16*pi);}
double miePhase(double mu,double g){return (1-g*g)/(4*pi*std::pow(1+g*g-2*g*std::clamp(mu,-1.,1.),1.5));}
std::optional<std::array<double,2>> raySphere(Vec o,Vec d,double r){
 double a=d.dot(d),b=o.dot(d),c=o.dot(o)-r*r,h=b*b-a*c;
 if(!(a>0)||h<0)return {};double s=std::sqrt(h);return std::array<double,2>{(-b-s)/a,(-b+s)/a};
}
}
