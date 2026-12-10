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
#include <mutex>
#include <locale>
namespace ua {
// UAR1: ASCII header (width height west east south north), then little
// endian signed 16-bit decimetres relative to a metre datum offset.
struct RegionalBounds {
 std::size_t w{},h{};double west{},east{},south{},north{},offset{};
 bool valid()const{
  return w>=8&&h>=8&&w<=4096&&h<=4096&&std::isfinite(west)&&std::isfinite(east)&&std::isfinite(south)&&std::isfinite(north)&&std::isfinite(offset)&&west>=-180.&&east<=180.&&east>west&&east-west<=30.&&south>=-90.&&north<=90.&&north>south&&north-south<=30.&&std::abs(offset)<=30000.;
 }
 bool operator==(const RegionalBounds&)const=default;
 std::size_t bytes()const{return w*h*2;}
 double spacing()const{return std::max((east-west)/w,(north-south)/h);}
 bool covers(double lon,double lat)const{return lon>west&&lon<east&&lat>south&&lat<north;}
};
inline std::optional<RegionalBounds> readRegionalHeader(std::ifstream& in){
 if(!in)return {};
 auto bytes=in.tellg();if(bytes<=0||bytes>std::streamoff(4096ull*4096*2+512))return {};
 in.seekg(0);std::string line;if(!std::getline(in,line)||line.size()>256)return {};
 std::istringstream header(line);header.imbue(std::locale::classic());
 std::string magic;RegionalBounds b;
 if(!(header>>magic>>b.w>>b.h>>b.west>>b.east>>b.south>>b.north>>b.offset)||magic!="UAR1"||!b.valid()||bytes!=std::streamoff(line.size()+1+b.bytes()))return {};
 header>>std::ws;if(!header.eof())return {};
 return b;
}
class RegionalElevation {
 std::size_t w_,h_;
 double west_,east_,south_,north_,offset_;
 std::vector<std::int16_t> heights_;
 public:
 RegionalElevation(std::size_t w,std::size_t h,double west,double east,double south,double north,double offset,std::vector<std::int16_t> data):
  w_(w),h_(h),west_(west),east_(east),south_(south),north_(north),offset_(offset),heights_(std::move(data)){
  if(w<8||h<8||w>4096||h>4096||heights_.size()!=w*h||!std::isfinite(west)||!std::isfinite(east)||!std::isfinite(south)||!std::isfinite(north)||!std::isfinite(offset)||west< -180.||east>180.||east<=west||east-west>30.||south< -90.||north>90.||north<=south||north-south>30.||std::abs(offset)>30000.)throw std::runtime_error("Invalid regional DEM");
 }
 static std::shared_ptr<const RegionalElevation> load(const std::filesystem::path& path,const RegionalBounds* expected=nullptr){
  std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return {};
  auto bounds=readRegionalHeader(in);if(!bounds||(expected&&*bounds!=*expected))return {};
  auto [w,h,west,east,south,north,offset]=*bounds;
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
  d=d.unit();return sampleDegrees(std::atan2(-d.z,d.x)*180./pi,std::asin(std::clamp(d.y,-1.,1.))*180./pi);
 }
 std::optional<std::pair<double,double>> sampleDegrees(double lon,double lat)const{
  if(!std::isfinite(lon)||!std::isfinite(lat)||lon<west_||lon>east_||lat<south_||lat>north_)return {};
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
// Immutable geographic index, demand-loaded payloads. Eviction never changes
// the mathematical result: the same sorted candidates are evaluated on a miss.
// Calls from the terrain worker and camera share a bounded synchronized cache.
class RegionalElevationCache {
 struct Entry {std::filesystem::path path;RegionalBounds bounds;mutable std::shared_ptr<const RegionalElevation> data;mutable std::uint64_t used{};mutable bool failed{};};
 std::vector<Entry> entries_;
 std::size_t budget_;
 mutable std::size_t resident_{};
 mutable std::uint64_t tick_{};
 mutable std::mutex mutex_;
 const RegionalElevation* acquire(const Entry& e)const{
  if(e.failed)return nullptr;
  if(e.data){e.used=++tick_;return e.data.get();}
  if(e.bounds.bytes()>budget_)return nullptr;
  while(resident_+e.bounds.bytes()>budget_){
   const Entry* victim=nullptr;
   for(const auto& x:entries_)if(x.data&&(!victim||x.used<victim->used))victim=&x;
   if(!victim)return nullptr;
   resident_-=victim->bounds.bytes();victim->data.reset();
  }
  e.data=RegionalElevation::load(e.path,&e.bounds);
  if(!e.data){e.failed=true;return nullptr;}
  e.used=++tick_;resident_+=e.bounds.bytes();return e.data.get();
 }
 public:
 explicit RegionalElevationCache(const std::filesystem::path& directory,const std::filesystem::path& legacy={},std::size_t budget=64ull*1024*1024):budget_(std::max<std::size_t>(128,budget)){
  std::vector<std::filesystem::path> paths;
  std::error_code ec;
  for(std::filesystem::directory_iterator it(directory,ec),end;!ec&&it!=end;it.increment(ec)){
   if(it->path().extension()==".uad"&&it->is_regular_file(ec))paths.push_back(it->path());
   if(paths.size()>=2048)break;
  }
  if(!legacy.empty())paths.push_back(legacy);
  std::sort(paths.begin(),paths.end());
  paths.erase(std::unique(paths.begin(),paths.end()),paths.end());
  for(const auto& p:paths){
   std::ifstream in(p,std::ios::binary|std::ios::ate);
   if(auto b=readRegionalHeader(in))entries_.push_back({p,*b,{},0,false});
  }
  std::stable_sort(entries_.begin(),entries_.end(),[](const Entry& a,const Entry& b){return a.bounds.spacing()<b.bounds.spacing();});
 }
 std::size_t size()const{return entries_.size();}
 std::size_t residentBytes()const{std::lock_guard lock(mutex_);return resident_;}
 double sample(Vec d,double global)const{
  if(entries_.empty())return global;
  d=d.unit();double lon=std::atan2(-d.z,d.x)*180./pi,lat=std::asin(std::clamp(d.y,-1.,1.))*180./pi;
  // Front-to-back feathered coverage: fine data wins, coarse overlapping
  // patches fill its edges and holes before falling back to global MOLA.
  double sum=0.,remaining=1.;
  bool any=false;for(const auto& e:entries_)if(e.bounds.covers(lon,lat)){any=true;break;}
  if(!any)return global;
  std::lock_guard lock(mutex_);
  for(const auto& e:entries_){
   if(!e.bounds.covers(lon,lat))continue;
   if(const auto* grid=acquire(e))if(auto v=grid->sampleDegrees(lon,lat)){
    sum+=remaining*v->second*v->first;remaining*=1.-v->second;
    if(remaining<=1e-10)return sum+remaining*global;
   }
  }
  return sum+remaining*global;
 }
};
}
