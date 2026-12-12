#pragma once
#include "atlas/core.hpp"
#include "atlas/regional_elevation.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
namespace ua {
// NASA MOLA MEGDR: signed big-endian metres above areoid, north to south,
// east longitude 0..360, pixel-centered. Approximated on a spherical reference.
class ElevationGrid {
 std::size_t w_,h_;
 std::vector<std::int16_t> values_;
 double scale_;
 std::function<double(Vec)> analytic_;
 std::function<double(Vec,double)> water_;
 std::shared_ptr<const RegionalElevation> region_;
 std::shared_ptr<const RegionalElevationCache> regions_;
 public:
 explicit ElevationGrid(std::function<double(Vec)> analytic,std::function<double(Vec,double)> water={}):w_(0),h_(0),scale_(1),analytic_(std::move(analytic)),water_(std::move(water)){if(!analytic_)throw std::runtime_error("Missing analytic elevation");}
 ElevationGrid(std::size_t w,std::size_t h,std::vector<std::int16_t> v,double scale=1,std::shared_ptr<const RegionalElevation> region={},std::shared_ptr<const RegionalElevationCache> regions={}):w_(w),h_(h),values_(std::move(v)),scale_(scale),region_(std::move(region)),regions_(std::move(regions)){
  if(!std::isfinite(scale)||scale<=0||w<2||h<2||w>11520||w!=2*h||values_.size()!=w*h)throw std::runtime_error("Invalid DEM grid");
 }
 static std::shared_ptr<const ElevationGrid> loadMola(const std::filesystem::path& path,bool regional=true){return load16(path,false,1.,-12000,25000,10000,{},regional?std::make_shared<const RegionalElevationCache>(path.parent_path()/"mars-regions",path.parent_path()/"mars-region.uad"):nullptr);}
 static std::shared_ptr<const ElevationGrid> loadLola(const std::filesystem::path& path){return load16(path,true,.5,-20000,24000,18000);}
 static std::shared_ptr<const ElevationGrid> load16(const std::filesystem::path& path,bool little,double scale,int minRaw,int maxRaw,int requiredHigh,std::shared_ptr<const RegionalElevation> region={},std::shared_ptr<const RegionalElevationCache> regions={}){
  constexpr std::size_t w=5760,h=2880;
  std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f||f.tellg()!=std::streamoff(w*h*2))return {};
  f.seekg(0);std::vector<std::int16_t> v(w*h);std::vector<unsigned char> row(w*2);
  int low=32767,high=-32768;
  for(std::size_t y=0;y<h;++y){if(!f.read(reinterpret_cast<char*>(row.data()),std::streamsize(row.size())))return {};for(std::size_t x=0;x<w;++x){int n=little?int(row[2*x+1])*256+row[2*x]:int(row[2*x])*256+row[2*x+1];if(n>=32768)n-=65536;if(n<minRaw||n>maxRaw)return {};low=std::min(low,n);high=std::max(high,n);v[y*w+x]=std::int16_t(n);}}
  if(low>=-1000||high<=requiredHigh)return {};
  return std::make_shared<const ElevationGrid>(w,h,std::move(v),scale,std::move(region),std::move(regions));
 }
 double waterDepth(Vec d,double bed)const{return water_?std::max(0.,water_(d,bed)):0.;}
 std::size_t width()const{return w_;}
 std::size_t height()const{return h_;}
 double metres(std::size_t x,std::size_t y)const{return scale_*values_.at(y*w_+x);}
 double sample(Vec d)const{
  if(analytic_)return analytic_(d);
  d=d.unit();double lon=std::atan2(-d.z,d.x)/(2*pi);
  double x=(lon-std::floor(lon))*w_-.5,y=std::clamp((.5-std::asin(std::clamp(d.y,-1.,1.))/pi)*h_-.5,0.,double(h_-1));
  int ix=int(std::floor(x)),iy=int(std::floor(y));double fx=x-ix,fy=y-iy;
  auto get=[&](int a,int b){int w=int(w_);return double(values_[std::size_t(std::clamp(b,0,int(h_-1)))*w_+std::size_t((a%w+w)%w)]);};
  double global=scale_*((get(ix,iy)*(1-fx)+get(ix+1,iy)*fx)*(1-fy)+(get(ix,iy+1)*(1-fx)+get(ix+1,iy+1)*fx)*fy);
  if(region_)if(auto sample=region_->sample(d))return std::lerp(global,sample->first,sample->second);
  return regions_?regions_->sample(d,global):global;
 }
};
}
