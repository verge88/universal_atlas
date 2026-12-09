#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <stdexcept>
namespace ua {
// NASA MOLA MEGDR: signed big-endian metres above areoid, north to south,
// east longitude 0..360, pixel-centered. Approximated on a spherical reference.
class ElevationGrid {
 std::size_t w_,h_;
 std::vector<std::int16_t> values_;
 public:
 ElevationGrid(std::size_t w,std::size_t h,std::vector<std::int16_t> v):w_(w),h_(h),values_(std::move(v)){
  if(w<2||h<2||w>11520||w!=2*h||values_.size()!=w*h)throw std::runtime_error("Invalid DEM grid");
 }
 static std::shared_ptr<const ElevationGrid> loadMola(const std::filesystem::path& path){
  constexpr std::size_t w=5760,h=2880;
  std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f||f.tellg()!=std::streamoff(w*h*2))return {};
  f.seekg(0);std::vector<std::int16_t> v(w*h);std::vector<unsigned char> row(w*2);
  int low=32767,high=-32768;
  for(std::size_t y=0;y<h;++y){if(!f.read(reinterpret_cast<char*>(row.data()),std::streamsize(row.size())))return {};for(std::size_t x=0;x<w;++x){int n=int(row[2*x])*256+row[2*x+1];if(n>=32768)n-=65536;if(n< -12000||n>25000)return {};low=std::min(low,n);high=std::max(high,n);v[y*w+x]=std::int16_t(n);}}
  if(low>=-1000||high<=10000)return {};
  return std::make_shared<const ElevationGrid>(w,h,std::move(v));
 }
 double sample(Vec d)const{
  d=d.unit();double lon=std::atan2(-d.z,d.x)/(2*pi);
  double x=(lon-std::floor(lon))*w_-.5,y=std::clamp((.5-std::asin(std::clamp(d.y,-1.,1.))/pi)*h_-.5,0.,double(h_-1));
  int ix=int(std::floor(x)),iy=int(std::floor(y));double fx=x-ix,fy=y-iy;
  auto get=[&](int a,int b){int w=int(w_);return double(values_[std::size_t(std::clamp(b,0,int(h_-1)))*w_+std::size_t((a%w+w)%w)]);};
  return (get(ix,iy)*(1-fx)+get(ix+1,iy)*fx)*(1-fy)+(get(ix,iy+1)*(1-fx)+get(ix+1,iy+1)*fx)*fy;
 }
};
}
