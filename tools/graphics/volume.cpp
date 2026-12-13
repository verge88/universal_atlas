#include "uaf.hpp"
#include <openvdb/openvdb.h>
#include <openvdb/io/File.h>
#if __has_include(<nanovdb/tools/CreateNanoGrid.h>)
#include <nanovdb/tools/CreateNanoGrid.h>
#include <nanovdb/io/IO.h>
#define UA_NANO_NEW 1
#else
#include <nanovdb/util/OpenToNanoVDB.h>
#include <nanovdb/util/IO.h>
#endif
#include <algorithm>
#include <iostream>
#include <string>
int main(int argc,char** argv){try{
 // Usage: atlas-volume-bake plasma|nebula output-prefix [input.vdb grid-name]
 if(argc!=3&&argc!=5)throw std::runtime_error("usage: atlas-volume-bake plasma|nebula prefix [input.vdb grid-name]");
 std::string kind=argv[1],prefix=argv[2];if(kind!="plasma"&&kind!="nebula")throw std::runtime_error("unknown volume kind");
 openvdb::initialize();
 openvdb::FloatGrid::Ptr grid;
 if(argc==5){
  openvdb::io::File input(argv[3]);input.open();grid=openvdb::gridPtrCast<openvdb::FloatGrid>(input.readGrid(argv[4]));input.close();
  if(!grid)throw std::runtime_error("expected a float density grid");
 }else{
  grid=openvdb::FloatGrid::create(0.f);grid->setName("density");grid->setGridClass(openvdb::GRID_FOG_VOLUME);
  auto a=grid->getAccessor();
  for(int z=0;z<64;++z)for(int y=0;y<64;++y)for(int x=0;x<64;++x){
   double scale=kind=="plasma"?4.8:2.7;
   double X=(x/63.-.5)*scale,Y=(y/63.-.5)*scale,Z=(z/63.-.5)*scale;
   double r=std::sqrt(X*X+Y*Y+Z*Z),angle=std::atan2(Z,X);
   double fil=.5+.5*std::sin(12*angle+5*r+2*std::sin(11*Y));
   double clump=.5+.5*std::sin(17*X+std::sin(13*Z))*std::cos(15*Y);
   double density=0.;
   if(kind=="plasma"&&r>1.&&r<1.65)density=std::exp(-8*(r-1))*(.15+.85*fil*clump);
   if(kind=="nebula"&&r<1.35)density=std::pow(std::max(0.,1.-r/1.35),.8)*(.12+.88*fil*clump);
   if(density>.002)a.setValue(openvdb::Coord(x,y,z),float(density));
  }
 }
 if(grid->activeVoxelCount()==0)throw std::runtime_error("empty volume");
 auto bounds=grid->evalActiveVoxelBoundingBox();
 if(argc==3)bounds=openvdb::CoordBBox(openvdb::Coord(0),openvdb::Coord(63));
 grid->setName("density");
 auto parent=std::filesystem::path(prefix).parent_path();if(!parent.empty())std::filesystem::create_directories(parent);
 openvdb::io::File output(prefix+".vdb");openvdb::GridPtrVec grids{grid};output.write(grids);output.close();
#if UA_NANO_NEW
 auto handle=nanovdb::tools::createNanoGrid(*grid);
#else
 auto handle=nanovdb::openToNanoVDB(*grid);
#endif
 nanovdb::io::writeGrid(prefix+".nvdb",handle);
 // Use NanoVDB's own tree accessor to generate the GPU texture, not the original grid.
 auto nano=handle.grid<float>();if(!nano)throw std::runtime_error("NanoVDB conversion failed");
 auto accessor=nano->getAccessor();
 std::vector<float> atlas(512*512*4,0.f);double total=0.;
 for(int z=0;z<64;++z)for(int y=0;y<64;++y)for(int x=0;x<64;++x){
  int ix=bounds.min().x()+int(std::lround((bounds.max().x()-bounds.min().x())*x/63.));
  int iy=bounds.min().y()+int(std::lround((bounds.max().y()-bounds.min().y())*y/63.));
  int iz=bounds.min().z()+int(std::lround((bounds.max().z()-bounds.min().z())*z/63.));
  float value=std::clamp(accessor.getValue(nanovdb::Coord(ix,iy,iz)),0.f,1.f);
  auto i=std::size_t(((z/8)*64+y)*512+(z%8)*64+x)*4;
  atlas[i]=atlas[i+1]=atlas[i+2]=value;atlas[i+3]=1.;total+=value;
 }
 if(!(total>0.))throw std::runtime_error("empty sampled volume");
 writeUaf(prefix+".uaf",512,512,atlas);
 std::cout<<"OpenVDB -> NanoVDB -> GPU atlas: "<<prefix<<" (density sum "<<total<<")\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
