#include "atlas/precision.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
int main(){try{
 for(auto base:{1.,1e5,1e9,2.7e9}){
  Vec p{base+.125,-base+.25,base+1.5},c{base,-base,base};Vec rel=relativeFloat(splitPosition(p),splitPosition(c));
  if((rel-(p-c)).length()>1e-5)throw std::runtime_error("high-low reconstruction");
 }
 Vec p{1e9+.001,1e9,0},c{1e9,1e9,0};if(std::abs(relativeFloat(splitPosition(p),splitPosition(c)).x-(p-c).x)>1e-6)throw std::runtime_error("sub-parsec offset");
 std::cout<<"GPU precision reference tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
