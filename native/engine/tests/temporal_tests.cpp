#include "atlas/temporal.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 TemporalKey k;k.position={6371000,0,0};k.forward={0,1,0};k.up={1,0,0};k.radius=6371000;k.width=1920;k.height=1080;
 TemporalHistory history;check(history.begin(k)==std::array<double,2>{}&&history.weight()==0,"first frame");
 std::set<std::array<double,2>> samples;
 for(int i=0;i<16;++i){history.commit();auto j=history.begin(k);check(std::abs(j[0])<.5&&std::abs(j[1])<.5,"subpixel jitter");samples.insert(j);}
 check(samples.size()==16&&history.weight()==.875,"bounded accumulation");
 auto moved=k;moved.position.x+=.1;check(history.begin(moved)==std::array<double,2>{}&&history.weight()==0,"no moving-camera ghost");
 history.commit();auto rotated=moved;rotated.up={0,0,1};check(history.begin(rotated)==std::array<double,2>{},"roll invalidation");
 history.commit();auto resized=rotated;resized.width=2560;check(history.begin(resized)==std::array<double,2>{},"resize invalidation");
 history.commit();resized.jd+=1.;check(history.begin(resized)==std::array<double,2>{},"date invalidation");
 history.commit();resized.identity++;check(history.begin(resized)==std::array<double,2>{},"world invalidation");
 std::cout<<"Temporal sampling tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
