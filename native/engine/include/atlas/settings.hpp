#pragma once
#include "atlas/core.hpp"
namespace ua {
struct Preferences {
 int fps=60,windowSize=4;
 bool vsync=false,fullscreen=false,invertY=false,showFps=true,showProvenance=true;
 double uiScale=1.5,fontScale=1.;
 bool starSurfaceDetail=true,starAnimation=true,starCorona=true,compatibilityStars=false;
 double starAnimationRate=1.,starActivity=1.;
 bool solarSystemContrast=true;
 double solarBackgroundDim=2.8;
 bool reflectedLight=true,autoExposure=true,pathTracing=false,nightInspection=true;
 int pathBounces=4;
 double pathScale=.5;
 double sensitivity=1,movement=1,timeRate=30,exposure=0;
 bool bloom=true,materialDetail=true,hdr=true,compatibility=true,gpuTerrain=true,virtualTextures=true;
 int textureCacheMiB=16;
 bool proceduralUniverse=true,temporalAA=true;
 bool atmosphere=true,clouds=true,ocean=true,dust=true,modelStars=true,lensing=true,disk=true,shift=true,diskMotion=true;
};
bool validPreferences(const Preferences& p);
struct ExoBookmark {
 std::string objectId,source;
 Camera local;
 bool surface=false;
};
struct Settings {
 Camera camera;
 double jd=2451545.;
 int quality=2;
 bool automatic=false,gaia=false,physical=false,hud=true;
 Preferences prefs;
 std::optional<ExoBookmark> exoplanet;
};
bool validSettings(const Settings& s);
std::optional<Settings> loadSettings(const std::filesystem::path& path);
bool saveSettings(const std::filesystem::path& path,const Settings& settings);
std::filesystem::path settingsPath();
struct QualityController {
 double average=1./60,elapsed=0;
 int update(double dt,int level,bool enabled,int fpsLimit=0);
};
}
