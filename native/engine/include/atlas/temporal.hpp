#pragma once
#include "atlas/core.hpp"
#include <array>
#include <algorithm>
#include <cstdint>
namespace ua {
// Stationary-camera accumulation only. Without motion vectors, a moving
// camera must use the current frame instead of reusing incorrect history.
struct TemporalKey {
 Vec position{},forward{},up{},sun{};
 double radius{},jd{};
 std::uint64_t identity{},flags{};
 int width{},height{};
};
inline bool temporalCompatible(const TemporalKey& a,const TemporalKey& b){
 return a.identity==b.identity&&a.flags==b.flags&&a.width==b.width&&a.height==b.height&&a.radius==b.radius&&a.jd==b.jd&&
 (a.position-b.position).length()<.0001&&(a.forward-b.forward).length()<1e-8&&(a.up-b.up).length()<1e-8&&(a.sun-b.sun).length()<1e-8;
}
inline double halton(unsigned i,unsigned base){double v=0.,f=1.;while(i){f/=base;v+=f*(i%base);i/=base;}return v;}
inline std::array<double,2> temporalJitter(unsigned frames){
 if(!frames)return {};
 unsigned i=1+(frames-1)%16;return {halton(i,2)-.5,halton(i,3)-.5};
}
struct TemporalHistory {
 TemporalKey key{};
 unsigned frames{};
 bool valid=false;
 void reset(){frames=0;valid=false;}
 std::array<double,2> begin(const TemporalKey& k){
  if(!valid||!temporalCompatible(key,k))reset();
  key=k;return temporalJitter(frames);
 }
 void commit(){valid=true;if(frames<4096)++frames;else frames=16+(frames%16)+1;}
 double weight()const{return valid?std::min(.875,double(frames)/(frames+1.)):0.;}
};
}
