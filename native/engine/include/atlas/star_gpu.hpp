#pragma once
#include "atlas/core.hpp"
#include <array>
#include <vector>
namespace ua {
class StarGpu {
 unsigned vao_{},quad_{},instances_{},shader_{};
 std::array<int,7> uniforms_{};
 std::vector<std::size_t> resident_;
 bool ready_{};
 std::size_t uploads_{};
 public:
 StarGpu()=default;
 ~StarGpu();
 StarGpu(const StarGpu&)=delete;
 StarGpu& operator=(const StarGpu&)=delete;
 void init();
 void draw(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model=false);
 void invalidate(){resident_.clear();}
 std::size_t uploads()const{return uploads_;}
};
}
