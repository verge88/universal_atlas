#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <future>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
namespace ua {
// Bounded asynchronous working set. All page bounds are equatorial parsecs.
// One disk task at a time; the last published draw set remains valid during I/O.
class GaiaPages {
 struct Page {std::filesystem::path file;std::size_t count;Vec lo,hi;};
 struct Resident {int index;std::vector<Object> objects;};
 std::vector<Page> pages_;
 std::future<std::vector<Object>> pending_;
 std::vector<Resident> cache_;
 std::vector<int> wanted_;
 std::vector<Object> active_;
 std::vector<std::size_t> ids_;
 int generation_=-1,requested_=-1;
 std::chrono::steady_clock::time_point next_{};
 std::string error_;
 std::unordered_set<int> failed_;
 Camera previous_{};
 int previousW_{},previousH_{};
 std::size_t previousBudget_{};
 double previousRadius_=0.,requestedRadius_=0.;
 bool dirty_=true;
 double previousEpochYear_=std::numeric_limits<double>::quiet_NaN();
 std::string release_="Gaia archive";
 static constexpr std::size_t maxResident=8,maxDraw=131072;
 bool cached(int index)const{return std::any_of(cache_.begin(),cache_.end(),[&](const auto& r){return r.index==index;});}
 bool wanted(int index)const{return std::find(wanted_.begin(),wanted_.end(),index)!=wanted_.end();}
 void publish(const Camera& c,int w,int h,std::size_t budget,double targetEpochYear,double radiusPc){
  if(cache_.empty())return;
  budget=std::min(budget,maxDraw);
  // Fairly interleave only camera-visible sources from each resident page.
  struct Ranked {const Object* object;Vec position;double distancePc;double mag;};
  std::vector<std::vector<Ranked>> lists;
  const Vec forward=c.forward(),right=c.right(),up=c.up();const double focal=h/(2*std::tan(pi/6));
  for(int index:wanted_){
   auto it=std::find_if(cache_.begin(),cache_.end(),[&](const auto& r){return r.index==index;});if(it==cache_.end())continue;
   std::vector<Ranked> list;list.reserve(it->objects.size());
   for(const auto& o:it->objects){
    Object current=propagateAstrometry(o,targetEpochYear);
    Vec d=current.position-c.position;double z=d.dot(forward);
    if(radiusPc>0.){if(d.length()>radiusPc)continue;}
    else if(z<=1e-12||std::abs(d.dot(right))*focal>(w*.5+32)*z||std::abs(d.dot(up))*focal>(h*.5+32)*z)continue;
    double mag=current.apparentMagnitude<90?current.apparentMagnitude+5*std::log10(std::max(1e-12,d.length())/current.distancePc):99.;
    list.push_back({&o,current.position,current.distancePc,radiusPc>0.?d.length():mag});
   }
   // Bright sources get priority within a page; stable source id breaks ties.
   std::size_t limit=std::min(budget,list.size());std::partial_sort(list.begin(),list.begin()+limit,list.end(),[](auto a,auto b){return a.mag==b.mag?a.object->id<b.object->id:a.mag<b.mag;});list.resize(limit);
   lists.push_back(std::move(list));
  }
  std::vector<Object> next;next.reserve(budget);std::unordered_set<std::string> seen;
  for(std::size_t i=0;next.size()<budget;++i){bool any=false;for(auto& list:lists){if(i>=list.size())continue;any=true;const auto& ranked=list[i];const auto& o=*ranked.object;
   if(seen.insert(o.id).second){
    Object current=o;current.position=ranked.position;current.distancePc=ranked.distancePc;
    current.ra=std::atan2(-ranked.position.z,ranked.position.x)*180./pi;if(current.ra<0)current.ra+=360.;
    current.dec=std::asin(std::clamp(ranked.position.y/ranked.distancePc,-1.,1.))*180./pi;
    next.push_back(std::move(current));
   }if(next.size()==budget)break;}if(!any)break;}
  // Avoid invalidating the GPU if the set is unchanged.
  bool same=next.size()==active_.size()&&std::equal(next.begin(),next.end(),active_.begin(),[](const auto& a,const auto& b){return a.id==b.id&&(a.position-b.position).length()<1e-14&&std::abs(a.distancePc-b.distancePc)<1e-14;});
  if(!same||generation_<0){active_=std::move(next);ids_.resize(active_.size());for(std::size_t i=0;i<ids_.size();++i)ids_[i]=i;++generation_;}
  dirty_=false;previous_=c;previousW_=w;previousH_=h;previousBudget_=budget;previousEpochYear_=targetEpochYear;previousRadius_=radiusPc;
 }
 public:
 explicit GaiaPages(const std::filesystem::path& dir){
  std::ifstream in(dir/"index.tsv");std::string line;if(!std::getline(in,line))return;
  if(line=="UA-GAIA-PAGES-1")release_="Gaia DR3";
  else if(line=="UA-GAIA-PAGES-2\tDR4")release_="Gaia DR4";
  else return;
  while(std::getline(in,line)){std::istringstream s(line);std::string name;Page p{};
   if(!(s>>name>>p.count>>p.lo.x>>p.lo.y>>p.lo.z>>p.hi.x>>p.hi.y>>p.hi.z)||p.count==0||p.count>100000||std::filesystem::path(name).filename()!=std::filesystem::path(name)||std::filesystem::path(name).extension()!=".tsv"||!std::isfinite(p.lo.length())||!std::isfinite(p.hi.length())||p.lo.x>p.hi.x||p.lo.y>p.hi.y||p.lo.z>p.hi.z)continue;
   p.file=dir/name;pages_.push_back(std::move(p));if(pages_.size()>=200000)break;
  }
 }
 bool available()const{return !pages_.empty();}
 std::size_t pages()const{return pages_.size();}
 std::size_t residentPages()const{return cache_.size();}
 const std::vector<Object>& objects()const{return active_;}
 const std::vector<std::size_t>& ids()const{return ids_;}
 int page()const{return generation_;}
 const std::string& error()const{return error_;}
 const std::string& release()const{return release_;}
 void update(const Camera& c,int w,int h,std::size_t budget=maxDraw,double targetEpochYear=2000.,double radiusPc=0.){
  if(w<=0||h<=0||pages_.empty())return;
  if(pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
   try{auto data=pending_.get();if(wanted(requested_)){
     if(cache_.size()>=maxResident){auto it=std::find_if(cache_.begin(),cache_.end(),[&](const auto& r){return !wanted(r.index);});if(it!=cache_.end())cache_.erase(it);else cache_.erase(cache_.begin());}
     cache_.push_back({requested_,std::move(data)});dirty_=true;
    }error_.clear();}
   catch(const std::exception& e){error_=e.what();failed_.insert(requested_);}
   requested_=-1;
  }
  auto now=std::chrono::steady_clock::now();
  if(now>=next_||radiusPc!=requestedRadius_){
   requestedRadius_=radiusPc;
   next_=now+std::chrono::milliseconds(500);
   Vec f=c.forward(),r=c.right(),u=c.up();double ty=std::tan(pi/6),tx=ty*w/h;
   std::vector<std::pair<double,int>> scores;scores.reserve(pages_.size());
   for(std::size_t i=0;i<pages_.size();++i){if(failed_.contains(int(i)))continue;auto& p=pages_[i];Vec center=(p.lo+p.hi)*.5-c.position,half=(p.hi-p.lo)*.5;
    auto visible=[&](Vec n){return center.dot(n)+std::abs(n.x)*half.x+std::abs(n.y)*half.y+std::abs(n.z)*half.z>=0;};
    double d=center.length(),radius=half.length(),alignment=d>0?center.dot(f)/d:1.;
    double q;
    if(radiusPc>0.){
     Vec gap{std::max(0.,std::abs(center.x)-half.x),std::max(0.,std::abs(center.y)-half.y),std::max(0.,std::abs(center.z)-half.z)};
     double distance=gap.length();if(distance>radiusPc)continue;
     q=1./(1.+distance);
    }else{
     if(!visible(f)||!visible(f*tx+r)||!visible(f*tx-r)||!visible(f*ty+u)||!visible(f*ty-u))continue;
     q=(.1+std::max(0.,alignment))*(.01+std::min(2.,radius/std::max(.01,d-radius)));
    }
    if(cached(int(i)))q*=1.08;
    scores.emplace_back(q,int(i));
   }
   std::size_t count=std::min(maxResident,scores.size());std::partial_sort(scores.begin(),scores.begin()+count,scores.end(),[](auto a,auto b){return a.first==b.first?a.second<b.second:a.first>b.first;});
   std::vector<int> next;for(std::size_t i=0;i<count;++i)next.push_back(scores[i].second);
   if(next!=wanted_){wanted_=std::move(next);dirty_=true;}
   if((c.position-previous_.position).length()>1e-9||c.yaw!=previous_.yaw||c.pitch!=previous_.pitch||w!=previousW_||h!=previousH_||budget!=previousBudget_||radiusPc!=previousRadius_||!std::isfinite(previousEpochYear_)||std::abs(targetEpochYear-previousEpochYear_)>1e-8)dirty_=true;
  }
  if(dirty_)publish(c,w,h,budget,targetEpochYear,radiusPc);
  if(!pending_.valid())for(int index:wanted_)if(!cached(index)&&!failed_.contains(index)){
   requested_=index;auto p=pages_[std::size_t(index)];pending_=std::async(std::launch::async,[p]{auto a=loadCatalog(p.file,p.count);if(a.size()!=p.count)throw std::runtime_error("Gaia page count mismatch");for(auto& o:a)if(o.kind!=Kind::star||o.source.rfind("ESA Gaia DR",0)!=0||o.distancePc<=0)throw std::runtime_error("Invalid Gaia page");return a;});break;
  }
 }
};
}
