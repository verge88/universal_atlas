#include "atlas/hydrology.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 auto elevation=[](Vec d){return d.y<-.65?-.001:.001+.0009*std::sin(12*d.x)*std::sin(9*d.z)+.0001*d.y;};
 auto rainfall=[](Vec d){return .5+.4*d.x;};
 Hydrology a(64,32,true,elevation,rainfall,3),b(64,32,true,elevation,rainfall,3);
 double rain=0,out=0,removed=0,deposit=0;int lakes=0,edges=0;const auto& c=a.cells();
 for(int i=0;i<int(c.size());++i){const auto& p=c[i];rain+=p.rain*p.area;
  check(p.rank>=0&&p.basin>=0&&p.spill>=p.bed&&p.runoff>=p.rain*p.area,"valid drainage cell");
  check(p.bed==b.cells()[i].bed&&p.downstream==b.cells()[i].downstream&&p.runoff==b.cells()[i].runoff,"deterministic simulation");
  if(p.downstream<0){out+=p.runoff;check(p.basin==i,"outlet basin");}
  else{auto& q=c[p.downstream];check(q.rank<p.rank&&q.spill<=p.spill&&q.basin==p.basin,"acyclic downhill filled route");++edges;}
  if(p.bed>0&&p.spill-p.bed>1e-6)++lakes;
  double delta=(p.bed-p.initial)*p.area;if(delta<0)removed-=delta;else deposit+=delta;
 }
 check(edges>0&&lakes>0,"routes and inland depressions");check(std::abs(out-rain)<1e-8*rain,"runoff conserved at outlets");
 check(removed>0&&deposit>0&&std::abs(removed-deposit)<1e-10,"sediment conserved");
 auto left=a.sample({-1,.2,1e-10}),right=a.sample({-1,.2,-1e-10});
 check(std::abs(left.bedDelta-right.bedDelta)<1e-9&&std::abs(left.runoff-right.runoff)<1e-5,"longitude seam continuity");
 Hydrology dry(64,32,false,elevation,rainfall,1);int roots=0;for(auto& p:dry.cells())if(p.downstream<0)++roots;check(roots==1&&dry.sample({1,0,0}).lakeMask==0,"dry world has no liquid lakes");
 std::cout<<"Hydrology drainage, lakes, and sediment tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
