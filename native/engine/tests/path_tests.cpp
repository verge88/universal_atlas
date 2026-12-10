#include "atlas/path_math.hpp"
#include "atlas/denoise_policy.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 if(!ua::denoiseCheckpoint(8,720,480)||ua::denoiseCheckpoint(9,720,480)||ua::denoiseCheckpoint(32,1920,1080)||!ua::denoiseCheckpoint(256,1024,1024))throw std::runtime_error("denoise checkpoint budget");
 auto t=traceSphere({0,0,4},{0,0,-1},{},1);check(t&&std::abs(*t-3)<1e-12,"primary hit");
 check(!traceSphere({0,0,4},{0,1,0},{},1),"miss");
 auto near=traceSphere({1e9,0,4},{0,0,-1},{1e9,0,0},1);check(near&&std::abs(*near-3)<1e-12,"camera-relative precision");
 auto inside=traceSphere({0,0,0},{1,0,0},{},1);check(inside&&*inside==1,"inside sphere");
 double omega=sphereSolidAngle(1,100000);check(std::abs(omega/(pi*1e-10)-1)<1e-9,"small cone solid angle");
 check(std::abs(sphereSolidAngle(1,2)-2*pi*(1-std::sqrt(.75)))<1e-12,"area light sampling");
 auto mean=averageSample({2,4,6},{4,8,12},1);check(mean.x==3&&mean.y==6&&mean.z==9,"running mean");
 std::cout<<"Path transport math passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
