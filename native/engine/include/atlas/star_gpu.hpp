#pragma once
#include "atlas/core.hpp"
#include <array>
#include <vector>
namespace ua {
class StarGpu {
 unsigned vao_{},quad_{},instances_{},shader_{};
 std::array<int,11> uniforms_{};
 std::vector<std::size_t> resident_;
 bool ready_{},residentModel_{},fallback_{};
 inline static bool forceCompatibility_=false;
 void release() noexcept;
 void drawFallback(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model,bool linear,bool halos,double exposure);
 std::size_t uploads_{};
 public:
 StarGpu()=default;
 ~StarGpu();
 StarGpu(const StarGpu&)=delete;
 StarGpu& operator=(const StarGpu&)=delete;
 void init();
 static void forceCompatibility(bool enabled){forceCompatibility_=enabled;}
 bool usingFallback()const{return fallback_;}
 void draw(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model=false,bool linear=false,bool halos=true,double exposure=0);
 void invalidate(){resident_.clear();}
 std::size_t uploads()const{return uploads_;}
};
}
