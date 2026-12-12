#include "atlas/procedural.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 SectorGalaxy g{123,{1e8,0,0},12000,false,4.};
 auto disk=galacticDensity(g,g.center+Vec{4000,0,0}),above=galacticDensity(g,g.center+Vec{4000,2000,0});
 check(disk.disk>above.disk&&galacticDensity(g,g.center).bulge>disk.bulge&&disk.dust>above.dust,"disk bulge and dust");
 g.morphology=-4;check(galacticDensity(g,g.center).disk==0,"elliptical morphology");g.morphology=4;
 Vec eye=g.center+Vec{4000,0,0};auto a=galaxyLod(g,eye,2048),b=galaxyLod(g,eye,2048);
 check(a.virtualStars>=1e9&&a.cells.size()<=2048&&!a.points.empty()&&a.localStars>0,"bounded hierarchy");
 check(std::abs(a.virtualStars-a.representedStars-a.localStars)<a.virtualStars*1e-10,"population conserved");
 std::set<std::uint64_t> ids;for(auto& x:a.cells){check(ids.insert(x.id).second&&x.population>0,"unique cells");auto parent=x.id>>3;while(parent){check(!ids.contains(parent),"no ancestor overlap");parent>>=3;}}
 check(a.points.size()==b.points.size(),"deterministic count");
 for(std::size_t i=0;i<a.points.size();++i){auto& x=a.points[i];check(x.id==b.points[i].id&&x.modelPopulation==b.points[i].modelPopulation&&(x.position-b.points[i].position).length()==0,"deterministic proxies");check(isProcedural(x)&&(x.position-eye).length()>40.,"not in fine neighbourhood");}
 auto small=galaxyLod(g,eye,64);check(small.cells.size()<=64,"quality budget");
 std::cout<<"Galaxy hierarchy tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
