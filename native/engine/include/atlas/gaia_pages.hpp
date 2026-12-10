#pragma once
#include "atlas/core.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <future>
#include <memory>
#include <sstream>
#include <stdexcept>
namespace ua {
// One bounded page resident; disk reads never block the render loop.
// The index bounds are in equatorial parsecs, matching the engine.
class GaiaPages {
 struct Page {std::filesystem::path file;std::size_t count;Vec lo,hi;};
 std::vector<Page> pages_;
 std::future<std::vector<Object>> pending_;
 std::vector<Object> active_;
 std::vector<std::size_t> ids_;
 int current_=-1,requested_=-1;
 std::chrono::steady_clock::time_point next_{};
 std::string error_;
 public:
 explicit GaiaPages(const std::filesystem::path& dir){
  std::ifstream in(dir/"index.tsv");std::string line;if(!std::getline(in,line)||line!="UA-GAIA-PAGES-1")return;
  while(std::getline(in,line)){std::istringstream s(line);std::string name;Page p{};
   if(!(s>>name>>p.count>>p.lo.x>>p.lo.y>>p.lo.z>>p.hi.x>>p.hi.y>>p.hi.z)||p.count==0||p.count>100000||std::filesystem::path(name).filename()!=std::filesystem::path(name)||std::filesystem::path(name).extension()!=".tsv"||!std::isfinite(p.lo.length())||!std::isfinite(p.hi.length())||p.lo.x>p.hi.x||p.lo.y>p.hi.y||p.lo.z>p.hi.z)continue;
   p.file=dir/name;pages_.push_back(std::move(p));if(pages_.size()>=200000)break;
  }
 }
 bool available()const{return !pages_.empty();}
 std::size_t pages()const{return pages_.size();}
 const std::vector<Object>& objects()const{return active_;}
 const std::vector<std::size_t>& ids()const{return ids_;}
 int page()const{return current_;}
 const std::string& error()const{return error_;}
 void update(const Camera& c,int w,int h){
  if(pending_.valid()){
   if(pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
   try{active_=pending_.get();current_=requested_;ids_.resize(active_.size());for(std::size_t i=0;i<ids_.size();++i)ids_[i]=i;error_.clear();}
   catch(const std::exception& e){error_=e.what();}
  }
  auto now=std::chrono::steady_clock::now();if(now<next_||pages_.empty()||w<=0||h<=0)return;next_=now+std::chrono::milliseconds(750);
  Vec f=c.forward(),r=c.right(),u=c.up();double ty=std::tan(pi/6),tx=ty*w/h;int best=-1;double score=-1;
  for(std::size_t i=0;i<pages_.size();++i){auto& p=pages_[i];Vec center=(p.lo+p.hi)*.5-c.position,half=(p.hi-p.lo)*.5;
   auto visible=[&](Vec n){return center.dot(n)+std::abs(n.x)*half.x+std::abs(n.y)*half.y+std::abs(n.z)*half.z>=0;};
   if(!visible(f)||!visible(f*tx+r)||!visible(f*tx-r)||!visible(f*ty+u)||!visible(f*ty-u))continue;
   double d=center.length(),radius=half.length(),alignment=d>0?center.dot(f)/d:1.;
   double q=(.1+std::max(0.,alignment))*std::min(2.,radius/std::max(.01,d-radius));
   if(int(i)==current_)q*=1.15;
   if(q>score){score=q;best=int(i);}
  }
  if(best<0||best==current_)return;
  requested_=best;auto p=pages_[std::size_t(best)];
  pending_=std::async(std::launch::async,[p]{auto a=loadCatalog(p.file,p.count);if(a.size()!=p.count)throw std::runtime_error("Gaia page count mismatch");for(auto& o:a)if(o.kind!=Kind::star||o.source!="ESA Gaia DR3")throw std::runtime_error("Invalid Gaia page");return a;});
 }
};
}
