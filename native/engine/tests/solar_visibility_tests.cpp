#include "atlas/solar_visibility.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 check(solarContrastWeight({})==1.,"origin contrast");
 check(solarContrastWeight({250./pcAu,0,0})==1.,"inner contrast");
 check(solarContrastWeight({500./pcAu,0,0})==0.,"outer contrast");
 double mid=solarContrastWeight({375./pcAu,0,0});
 check(std::abs(mid-.5)<1e-12,"smooth midpoint");
 check(std::abs(solarBackgroundExposureBias({120./pcAu,0,0},2.8)+2.8)<1e-12,"inner EV dim");
 check(solarBackgroundExposureBias({600./pcAu,0,0},2.8)==0.,"outside unchanged");
 check(solarBackgroundExposureBias({0,0,0},9)==-4.,"EV clamp");
 std::cout<<"Solar visibility tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
