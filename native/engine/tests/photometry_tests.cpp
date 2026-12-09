#include "atlas/photometry.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
int main(){try{
 if(filmic(0)!=0||filmic(1)<.7||filmic(16)>1||filmic(.5)>=filmic(1))throw std::runtime_error("filmic curve");
 if(std::abs(linearToSrgb(.18)-.4613561295)>1e-8||linearToSrgb(0)!=0)throw std::runtime_error("sRGB transfer");
 if(ggxDistribution(1,.1)<=ggxDistribution(1,.7)||!std::isfinite(ggxDistribution(1,0)))throw std::runtime_error("GGX lobe");
 std::cout<<"Photometry reference tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
