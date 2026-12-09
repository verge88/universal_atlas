#pragma once
#include "atlas/core.hpp"
#include "raylib.h"
#include <vector>
namespace ua {
struct Hit {std::size_t index;double x,y;};
class Renderer {
 std::vector<Hit> hits_;
 Mesh planetMesh_{};
 Material planetMaterial_{};
 bool terrainReady_=false;
 public:
 ~Renderer();
 Renderer()=default;
 Renderer(const Renderer&)=delete;
 Renderer& operator=(const Renderer&)=delete;
 void catalog(const std::vector<Object>& objects,const Camera& camera,Mode mode,int filter,int selected,int w,int h);
 void solar(const Camera& camera,double jd,int selected,int w,int h,bool physical);
 std::optional<std::size_t> pick(float x,float y)const;
 void rebuildTerrain(unsigned seed);
 void terrain(double yaw,double pitch,double distance);
};
}
