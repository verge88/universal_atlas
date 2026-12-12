#pragma once
#include "atlas/core.hpp"
#include "raylib.h"
#include <cstdint>
#include <array>
#include <vector>
namespace ua {
class StarGpu {
 unsigned vao_{},quad_{},instances_{},shader_{};
 std::array<int,15> uniforms_{};
 std::vector<double> glareFluxAtOnePc_;
 int plasmaQuality_=2,lastFallbackResolution_=0;
 Texture2D observedDetail_{},plasmaVolume_{},particleAtlas_{},microDetail_{};
 std::vector<std::size_t> resident_;
 std::array<float,4> surface_{0,1,1,1};
 bool ready_{},residentModel_{},fallback_{},glareActive_{};
 inline static bool forceCompatibility_=false;
 struct FallbackSurface {
  Texture2D texture{};
  std::array<double,25> parameters{};
  std::array<double,18> view{};
  struct PixelGeometry {float x{},y{},z{},mu{},coverage{},localRadius{};};
  std::vector<PixelGeometry> geometry;
  std::vector<Color> pixels;
  std::uint64_t used{};
  std::uint32_t seed{};
  double gain{},lastViewMotion=-1e9;
  bool linear{};
 };
 std::array<FallbackSurface,3> fallbackSurfaces_{};
 std::uint64_t fallbackFrame_{};
 std::size_t fallbackGeometryBuilds_{};
 void drawFallbackCorona(const Object& star,const Camera& cam,int w,int h,bool linear,double exposure);
 bool drawFallbackSurface(const Object& star,const Camera& cam,int w,int h,bool linear,double exposure);
 void release() noexcept;
 void drawFallback(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model,bool linear,bool halos,double exposure,bool glareOnly,double glareVisibility);
 std::size_t uploads_{};
 public:
 StarGpu()=default;
 ~StarGpu();
 StarGpu(const StarGpu&)=delete;
 StarGpu& operator=(const StarGpu&)=delete;
 void init();
 void surfaceEffects(double time,bool detail,bool corona,double activity){surface_={float(time),detail?1.f:0.f,corona?1.f:0.f,float(activity)};}
 void plasmaQuality(int quality){plasmaQuality_=quality<0?0:quality>2?2:quality;}
 static void forceCompatibility(bool enabled){forceCompatibility_=enabled;}
 bool usingFallback()const{return forceCompatibility_||fallback_;}
 bool glareActive()const{return glareActive_;}
 int fallbackResolution()const{return lastFallbackResolution_;}
 int observationResolution()const{return observedDetail_.width;}
 int microResolution()const{return microDetail_.width;}
 void draw(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model=false,bool linear=false,bool halos=true,double exposure=0,bool glareOnly=false,double glareVisibility=1.);
 void invalidate(){resident_.clear();}
 std::size_t fallbackGeometryBuilds()const{return fallbackGeometryBuilds_;}
 std::size_t uploads()const{return uploads_;}
};
}
