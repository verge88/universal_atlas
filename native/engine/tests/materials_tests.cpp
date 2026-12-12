#include "atlas/materials.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 for(int k=0;k<materialCount;++k){
  auto kind=GroundMaterial(k);
  for(int j=0;j<20;++j){auto a=sampleGroundMaterial(kind,j*.037,.211),b=sampleGroundMaterial(kind,j*.037+1,.211-2);
   check(std::abs(a.height-b.height)<1e-10&&std::abs(a.dx-b.dx)<1e-9,"periodic height and normal");
   check(a.modulation>0&&a.modulation<=1.5&&a.roughness>=.12&&a.roughness<=1&&std::abs(a.dx)<=1&&std::abs(a.dy)<=1&&a.occlusion>0&&a.occlusion<=1,"physical channel ranges");
  }
 }
 check(groundMaterials[int(GroundMaterial::ice)].roughness<groundMaterials[int(GroundMaterial::sand)].roughness,"distinct dielectric response");
 auto a=buildMaterialAtlas(),b=buildMaterialAtlas();check(a.color==b.color&&a.response==b.response,"deterministic material maps");
 check(a.color.size()==std::size_t(materialWidth)*materialHeight*4&&a.response.size()==a.color.size(),"atlas dimensions");
 for(auto* tex:{&a.color,&a.response})for(int k=0;k<materialCount;++k){
  auto pixel=[&](int x,int y,int c){return (*tex)[(std::size_t(k/materialColumns*materialSide+y)*materialWidth+k%materialColumns*materialSide+x)*4+c];};
  for(int p=0;p<materialSide;++p)for(int c=0;c<4;++c){check(pixel(0,p,c)==pixel(128,p,c)&&pixel(1,p,c)==pixel(129,p,c),"horizontal guard");check(pixel(p,0,c)==pixel(p,128,c)&&pixel(p,1,c)==pixel(p,129,c),"vertical guard");}
 }
 // Native finer samples are not a constant 2x enlargement.
 auto stone=sampleGroundMaterial(GroundMaterial::regolith,.137,.263);
 auto adjacent=sampleGroundMaterial(GroundMaterial::regolith,.137+1./128.,.263);
 check(std::abs(stone.height-adjacent.height)>1e-5,"regolith native sample variation");
 check(materialPhase(6371000.125)==56.125&&materialPhase(-.25)==63.75,"precision preserving phase");
 std::cout<<"PBR material library tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
