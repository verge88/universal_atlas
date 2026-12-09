#include "atlas/terrain.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 for(double v:{-1.,-.5,0.,.5,1.})check((cubeDirection(0,-1,v)-cubeDirection(4,1,v)).length()<1e-12,"cube edge continuity");
 auto far=terrainTiles({0,0,30},96),near=terrainTiles({0,0,1.00001},96);
 check(far.size()==6&&near.size()>far.size()&&near.size()<=96,"LOD budget/refinement");
 std::set<std::uint64_t> ids;double area=0;for(auto t:near){ids.insert(t.id);area+=t.size*t.size;}
 check(ids.size()==near.size()&&std::abs(area-24)<1e-10,"disjoint full frontier");
 for(auto a:ids)for(auto b:ids)if(a!=b){auto p=b;while(p>7){p>>=3;check(p!=a,"ancestor in frontier");}}
 auto mesh=buildPatch(far[0],6371000,42,12);
 check(mesh.positions.size()==3*(13*13+48)&&mesh.indices.size()==6*(12*12+48),"mesh topology");
 check(mesh.positions.size()==mesh.normals.size(),"normals");
 for(auto i:mesh.indices)check(i<mesh.positions.size()/3,"index range");
 Vec d=cubeDirection(0,-1,-1),p=terrainPoint(d,42)*6371000;
 Vec vertex=mesh.origin+Vec{mesh.positions[0],mesh.positions[1],mesh.positions[2]};
 check((vertex-p).length()<1,"patch local coordinates");
 SurfaceCamera c;c.reset(6371000,42);c.descending=true;
 for(int i=0;i<200;++i)c.update(.1);
 check(!c.descending&&std::abs(c.altitude()-2)<1e-6,"assisted landing");
 c.move(0,0,-1,.1,true);check(c.altitude()>=1.999999,"radial collision");
 c.move(0,0,1,.1,true);check(c.altitude()>2,"ascend");
 check(std::abs(c.forward().dot(c.viewUp()))<1e-12,"orthogonal camera");
 c.zoom(100);check(c.altitude()>=1.999999,"zoom collision");
 std::cout<<"Terrain tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
