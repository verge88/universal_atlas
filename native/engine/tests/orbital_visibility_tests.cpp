#include "atlas/orbital_visibility.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 OpaqueSphere earth{{0,0,4},1};std::vector<OpaqueSphere> bodies{earth};
 auto t=opaqueRayHit({}, {0,0,1},earth);check(t&&std::abs(*t-3)<1e-12,"near intersection");
 check(hiddenCenter({}, {0,0,1000},bodies),"distant nebula hidden");
 check(hiddenCenter({}, {0,0,7},bodies,.1),"rear asteroid hidden");
 check(!hiddenCenter({}, {0,0,2},bodies,.1),"foreground asteroid visible");
 check(!hiddenCenter({}, {30,0,100},bodies),"off-disc background visible");
 check(!opaqueRayHit({}, {0,0,-1},earth),"back ray");
 Vec origin{1e9,0,0};OpaqueSphere local{origin+Vec{0,0,4},1};
 auto near=opaqueRayHit(origin,{0,0,1},local);check(near&&std::abs(*near-3)<1e-12,"camera-relative precision");
 std::cout<<"Orbital visibility tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
