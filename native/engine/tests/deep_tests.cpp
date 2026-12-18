#include "atlas/deep_space.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 check(deepSeed("SDSS 42")==deepSeed("SDSS 42")&&deepSeed("SDSS 42")!=deepSeed("SDSS 43"),"stable seed");
 auto left=deepStructure(42),right=deepStructure(42+8192);
 check((left.offset-right.offset).length()>1.&&left.winding!=right.winding,"old noise alias");
 bool positive=false,negative=false;
 for(unsigned i=0;i<512;++i){
  auto m=deepStructure(i);positive|=m.winding>0;negative|=m.winding<0;
  check(m.axes.y>0&&m.arms>=2&&m.arms<=5&&m.light.z>0,"physical scales");
 }
 check(positive&&negative,"both winding directions");
 for(int k=0;k<5;++k){auto kind=DeepKind(k);auto a=generateDeepPoints(kind,42,2048),b=generateDeepPoints(kind,42,2048),c=generateDeepPoints(kind,43,2048);
  check(a.size()==2048&&b.size()==a.size(),"count");check((a[0]-c[0]).length()>1e-8,"seed difference");
  for(std::size_t i=0;i<a.size();++i)check(std::isfinite(a[i].length())&&a[i].length()<=1.30000001&&(a[i]-b[i]).length()==0,"bounded reproducible points");
 }
 auto a=generateDeepPoints(DeepKind::spiral,42,8192),b=generateDeepPoints(DeepKind::elliptical,42,8192);
 double ay=0,by=0;for(auto p:a)ay+=std::abs(p.y);for(auto p:b)by+=std::abs(p.y);check(ay<by*.6,"spiral disc flattening");
 bool rejected=false;try{generateDeepPoints(DeepKind::cluster,0,65537);}catch(const std::range_error&){rejected=true;}check(rejected,"point budget");
 std::cout<<"Deep space tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
