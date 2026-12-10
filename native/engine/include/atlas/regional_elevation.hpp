#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <utility>
namespace ua {
// UAR1: ASCII header (width height west east south north), then little
// endian signed 16-bit decimetres relative to a metre datum offset.
class RegionalElevation {
 std::size_t w_,h_;
 double west_,east_,south_,north_,offset_;
 std::vector<std::int16_t> heights_;
 public:
 RegionalElevation(std::size_t w,std::size_t h,double west,double east,double south,double north,double offset,std::vector<std::int16_t> data):
  w_(w),h_(h),west_(west),east_(east),south_(south),north_(north),offset_(offset),heights_(std::move(data)){
  if(w<8||h<8||w>4096||h>4096||heights_.size()!=w*h||!std::isfinite(west)||!std::isfinite(east)||!std::isfinite(south)||!std::isfinite(north)||!std::isfinite(offset)||west< -180.||east>180.||east<=west||east-west>30.||south< -90.||north>90.||north<=south||north-south>30.||std::abs(offset)>30000.)throw std::runtime_error("Invalid regional DEM");
 }
 static std::shared_ptr<const RegionalElevation> load(const std::filesystem::path& path){
  std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return {};
  auto bytes=in.tellg();if(bytes<=0||bytes>std::streamoff(4096ull*4096*2+512))return {};
  in.seekg(0);std::string line;if(!std::getline(in,line)||line.size()>256)return {};
  std::istringstream header(line);std::string magic;std::size_t w=0,h=0;double west=0,east=0,south=0,north=0,offset=0;
  if(!(header>>magic>>w>>h>>west>>east>>south>>north>>offset)||magic!="UAR1"||w<8||h<8||w>4096||h>4096||bytes!=std::streamoff(line.size()+1+w*h*2))return {};
  std::vector<std::int16_t> data(w*h);std::vector<unsigned char> row(w*2);
  for(std::size_t y=0;y<h;++y){
   if(!in.read(reinterpret_cast<char*>(row.data()),std::streamsize(row.size())))return {};
   for(std::size_t x=0;x<w;++x){int value=int(row[x*2])+256*int(row[x*2+1]);if(value>=32768)value-=65536;data[y*w+x]=std::int16_t(value);}
  }
  try{return std::make_shared<const RegionalElevation>(w,h,west,east,south,north,offset,std::move(data));}catch(const std::exception&){return {};}
 }
 // Return a height and edge weight. Any invalid interpolation corner
 // falls back to the global datum; blend within an eight-sample border.
 std::optional<std::pair<double,double>> sample(Vec d)const{
  d=d.unit();double lon=std::atan2(-d.z,d.x)*180./pi,lat=std::asin(std::clamp(d.y,-1.,1.))*180./pi;
  if(lon<west_||lon>east_||lat<south_||lat>north_)return {};
  double x=(lon-west_)/(east_-west_)*w_-.5,y=(north_-lat)/(north_-south_)*h_-.5;
  double border=std::min({x,y,double(w_-1)-x,double(h_-1)-y});
  if(border<=0.)return {};
  int ix=std::min(int(w_)-2,int(std::floor(x))),iy=std::min(int(h_)-2,int(std::floor(y)));
  double fx=x-ix,fy=y-iy;
  auto a=heights_[std::size_t(iy)*w_+ix],b=heights_[std::size_t(iy)*w_+ix+1],c=heights_[std::size_t(iy+1)*w_+ix],e=heights_[std::size_t(iy+1)*w_+ix+1];
  if(a==-32768||b==-32768||c==-32768||e==-32768)return {};
  double v=offset_+.1*((a*(1.-fx)+b*fx)*(1.-fy)+(c*(1.-fx)+e*fx)*fy);
  double weight=std::clamp(border/8.,0.,1.);weight*=weight*(3.-2.*weight);
  return std::pair{v,weight};
 }
};
}
