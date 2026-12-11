#pragma once
#include "atlas/lighting.hpp"
#include "atlas/color_gpu.hpp"
#include "raylib.h"
#include "atlas/path_denoiser.hpp"
#include "atlas/path_guides.hpp"
#include <array>
namespace ua {
class PathGpu {
 Shader trace_{},display_{};
 PathDenoiser denoiser_;
 PathGuides guides_;
 Texture2D atlas_{},relief_{};
 int reliefBody_=-1,activeRelief_=-1;
 double reliefMin_=0.,reliefMax_=0.;
 void prepareRelief(int id);
 ColorGpu virtualColor_;
 std::uint64_t colorRevision_=0;
 int colorBody_=-1;
 std::array<RenderTexture2D,2> targets_{};
 int width_{},height_{},samples_{},front_{};
 bool failed_{},hasState_{};
 Camera previous_{};
 double jd_{};
 int bounces_{};
 bool reflected_{},atmosphere_{},clouds_{},cloudAtlas_{},nightAtlas_{},nightInspection_{};
 int atmosphericQuality_{};
 bool aurora_{};double plasmaActivity_{},plasmaClock_{};
 bool init();
 bool resize(int w,int h);
 void releaseTargets();
 public:
 PathGpu()=default;
 ~PathGpu();
 PathGpu(const PathGpu&)=delete;
 PathGpu& operator=(const PathGpu&)=delete;
 void invalidate(){hasState_=false;samples_=0;}
 int samples()const{return samples_;}
 int width()const{return width_;}
 int height()const{return height_;}
 bool draw(const Camera& camera,double jd,int bounces,double scale,bool reflected,bool adapt,double exposure,int selected,const std::vector<StellarEmitter>& stars,bool virtualTextures=true,int cacheMiB=16,bool atmosphere=true,int quality=2,bool clouds=true,bool nightInspection=true,bool aurora=true,double plasmaTime=0.,double plasmaActivity=1.);
};
}
