#include "atlas/surface_pages.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 for(int mib:{8,16,24,32}){int n=colorAtlasColumns(mib);check(n*n*colorPageBytes<=std::size_t(mib)*1048576,"budget");check((n+1)*(n+1)*colorPageBytes>std::size_t(mib)*1048576,"maximal atlas");}
 Tile root{0,0,-1,-1,2,1};auto t=root;
 for(int i=0;i<19;++i)t=tileChildren(t)[i%4];
 auto p=colorAncestor(t,2);check(p.depth==2&&p.id==colorAncestor(t,2).id,"ancestor");
 check(t.u>=p.u&&t.v>=p.v&&t.u+t.size<=p.u+p.size&&t.v+t.size<=p.v+p.size,"ancestor bounds");
 auto uv=colorPageTransform(root,root,12,11);double side=11*colorSide;
 check(std::abs(uv[0]*side-131)<.001&&std::abs(uv[1]*side-131)<.001&&std::abs(uv[2]*side-128)<.001,"border transform");
 auto kids=tileChildren(root);auto a=colorPageTransform(kids[0],root,0,11),b=colorPageTransform(kids[1],root,0,11);
 check(std::abs(a[0]+a[2]-b[0])<1e-8,"shared ancestor edge");
 auto deep=colorPageTransform(t,p,0,11);check(deep[2]>0&&deep[2]<1e-5,"deep local UV");
 std::cout<<"Virtual surface pages tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
