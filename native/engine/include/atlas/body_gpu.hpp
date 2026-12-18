#pragma once
#include "atlas/body_visual.hpp"
#include "atlas/color_gpu.hpp"
#include "atlas/lighting.hpp"
#include "raylib.h"
#include <array>
namespace ua {
class BodyGpu {
 Shader shader_{};
 std::array<Texture2D,15> maps_{},airLuts_{};
 std::array<bool,15> airLutAttempted_{};
 std::array<bool,15> attempted_{},ultraAttempted_{};
 std::array<Texture2D,15> ultra_{};
 std::array<std::filesystem::path,15> ultraRoot_{};
 std::array<unsigned long long,15> ultraUsed_{};
 unsigned long long mapTick_=0;
 int quality_=2;
 ColorGpu orbitalColor_;
 bool virtualColor_=true;
 int colorBudget_=16,virtualBody_=-1;
 std::size_t activeOrbitalPages_=0;
 int activeMapWidth_=0;
 bool shaderFailed_{};
 bool atmosphere_=true,clouds_=true,earthExtrasAttempted_=false;
 Texture2D night_{},cloudMap_{},relief_{};
 int reliefBody_=-1;double reliefMin_=0.,reliefMax_=0.;
 void prepareRelief(int id,double radiusM);
 bool reflected_=true,adapt_=true,nightInspection_=true;double exposure_=0;
 bool aurora_=true;double plasmaTime_=0,plasmaActivity_=1;
 const std::vector<StellarEmitter>* emitters_=nullptr;
 public:
 ~BodyGpu();
 void atmosphere(bool on){atmosphere_=on;}
 void clouds(bool on){clouds_=on;}
 void quality(int value){quality_=value<0?0:value>2?2:value;}
 void virtualColor(bool on,int mib){if(virtualColor_&&!on)orbitalColor_.reset();virtualColor_=on;colorBudget_=mib;}
 void virtualBody(int id){virtualBody_=id;activeOrbitalPages_=0;activeMapWidth_=0;}
 std::size_t orbitalPages()const{return activeOrbitalPages_;}
 int orbitalMapWidth()const{return activeMapWidth_;}
 int cloudMapWidth()const{return cloudMap_.width;}
 void spaceWeather(double time,bool enabled,double activity){plasmaTime_=time;aurora_=enabled;plasmaActivity_=activity;}
 void lighting(bool reflected,bool adapt,double ev,const std::vector<StellarEmitter>& stars){reflected_=reflected;adapt_=adapt;exposure_=ev;emitters_=&stars;}
 void nightInspection(bool on){nightInspection_=on;}
 bool draw(int id,Vec position,double radius,const Camera& cam,int w,int h,double jd,bool world);
};
}
