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
 auto shell=pathAirInterval(3.,0.,.02,2.);
 check(shell&&std::abs(shell->begin+1.02)<1e-12&&std::abs(shell->end+1.)<1e-12,"atmospheric ray clipped at ground");
 auto limb=pathAirInterval(3.,1.01,.02,1e30);
 check(limb&&limb->begin<0&&limb->end>0,"atmospheric limb without ground");
 check(!pathAirInterval(3.,1.1,.02,1e30)&&!pathAirInterval(3.,0.,.02,1.),"atmospheric miss and foreground occlusion");
 auto insideAir=pathAirInterval(-1.01,0.,.02,1e30);
 check(insideAir&&std::abs(insideAir->end-insideAir->begin-.01)<1e-12,"outward atmospheric ray");
 check(pathAirVisibility(1.,-.1,.003)==0.&&pathAirVisibility(1.,.1,.003)==1.&&std::abs(pathAirVisibility(1.,0.,.003)-.5)<1e-12,"finite sun horizon visibility");
 check(pathAirVisibility(1.02,-.1,.003)>0.99,"elevated twilight");
 auto mean=averageSample({2,4,6},{4,8,12},1);check(mean.x==3&&mean.y==6&&mean.z==9,"running mean");
 Vec n{0,1,0},v=Vec{.3,.9,.1}.unit(),l=Vec{-.5,.8,.2}.unit();
 check(std::abs(terrainBrdf(n,v,l,.45,.84,.04)-terrainBrdf(n,l,v,.45,.84,.04))<1e-12,"BRDF reciprocity");
 check(terrainBrdf(n,v,{0,-1,0},.45,.84,.04)==0.,"no below-surface scattering");
 check(terrainGgxD(1.,.32)>terrainGgxD(1.,.91),"roughness broadens specular");
 // Numerical hemispherical energy check for representative ground and ice.
 for(double rough:{.32,.84,.93})for(double mu:{.2,.6,1.}){
  Vec view{std::sqrt(1.-mu*mu),mu,0.};double sum=0.;
  for(int y=0;y<128;++y)for(int x=0;x<128;++x){
   double c=(y+.5)/128.,a=2*pi*(x+.5)/128.,s=std::sqrt(1.-c*c);
   Vec light{s*std::cos(a),c,s*std::sin(a)};
   sum+=terrainBrdf(n,view,light,.45,rough,.04)*c*2*pi/(128.*128.);
  }
  check(std::isfinite(sum)&&sum>0.&&sum<1.,"bounded hemispherical energy");
 }
 for(double F:{0.,.04,.5,1.})for(bool planets:{false,true}){
  auto p=orbitalProposal(F,planets);
  check(p.diffuse>0.&&p.specular>0.&&p.planet>=0.&&std::abs(p.diffuse+p.specular+p.planet-1.)<1e-12,"orbital mixture normalization");
  if(!planets)check(p.planet==0.,"no unavailable planet proposal");
 }
 check(terrainBrdf(n,v,l,.003,.15,.0204)>=0.,"ocean rough dielectric");
 for(int i=0;i<100;++i){
  Vec p{.31*i,2.4,-.17*i};double wave=oceanWaveHeight(p,.7,1.);
  check(std::abs(wave)<=.660001,"wave displacement bound");
  check(std::abs(wave-oceanWaveHeight(p+Vec{64,0,0},.7,1.))<1e-10,"wave phase period");
  check(oceanWaveHeight(p,.7,20.)==0.,"unresolved wave geometry filtered");
 }
 check(potentialEclipse({0,0,10},{0,0,1},100,1,.2,.004),"eclipse candidate on solar axis");
 check(!potentialEclipse({10,0,10},{0,0,1},100,1,.2,.004),"reject lateral eclipse candidate");
 check(!potentialEclipse({0,0,110},{0,0,1},100,1,.2,.004),"reject beyond Sun");
 auto vertical=ringRayIntervals({1.8,1,0},{0,-1,0},{0,1,0},1.3,2.4,.001,100.);
 check(std::abs(vertical[1]-vertical[0]-.002)<1e-12,"ring vertical optical slab");
 auto edgeOn=ringRayIntervals({-3,0,0},{1,0,0},{0,1,0},1.3,2.4,.001,100.);
 check(std::abs(edgeOn[0]-.6)<1e-12&&std::abs(edgeOn[1]-1.7)<1e-12&&std::abs(edgeOn[2]-4.3)<1e-12&&std::abs(edgeOn[3]-5.4)<1e-12,"ring edge-on annulus segments");
 auto hole=ringRayIntervals({0,1,0},{0,-1,0},{0,1,0},1.3,2.4,.001,100.);
 check(hole[1]==hole[0]&&hole[3]==hole[2],"ring inner hole");
 auto stationary=pathReproject({0,0,1},10.,{},{0,0,1},{1,0,0},{0,1,0},1.6);
 check(stationary&&std::abs(stationary->x-.5)<1e-12&&stationary->z==10.,"stationary temporal projection");
 auto shifted=pathReproject({0,0,1},10.,{1,0,0},{0,0,1},{1,0,0},{0,1,0},1.6);
 check(shifted&&std::abs(shifted->x-(.5+1./(10.*1.154700538*1.6)))<1e-12&&std::abs(shifted->z-std::sqrt(101.))<1e-12,"translated temporal projection");
 check(!pathReproject({0,0,1},10.,{3,0,0},{0,0,1},{1,0,0},{0,1,0},1.6),"reject excessive parallax");
 check(!pathReproject({0,0,-1},10.,{},{0,0,1},{1,0,0},{0,1,0},1.6),"reject behind camera");
 double integral=0.,meanCos=0.;
 for(int i=0;i<16384;++i){
  double mu=-1.+2.*(i+.5)/16384.;
  integral+=mediumHg(mu,.72)*4*pi/16384.;
  meanCos+=mediumHgCosine((i+.5)/16384.,.72)/16384.;
 }
 check(std::abs(integral-1.)<1e-5&&std::abs(meanCos-.72)<1e-6,"normalized HG phase and sampler");
 check(std::abs(mediumDistancePdf(10.,2.,true)*2.+mediumDistancePdf(10.,2.,false)*8.-1.)<1e-12,"cloud distance proposal normalized");
 check(std::abs(mediumDistancePdf(10.,0.,false)-.1)<1e-12,"clear air distance proposal");
 Vec a{30.123456789,12.987654321,-8.123456789},b=a+Vec{2e-8,-4e-8,3e-8};
 auto delta=splitPathDelta(splitPathPosition(b),splitPathPosition(a));
 check((delta-(b-a)).length()<1e-12,"split heliocentric relative precision");
 check(splitPathDelta(splitPathPosition(a),splitPathPosition(a)).length()==0.,"split identical coordinates");
 std::cout<<"Path transport math passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
