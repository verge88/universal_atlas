#pragma once
#include "atlas/core.hpp"
namespace ua {
struct Preferences {
 int fps=60,windowSize=1;
 bool vsync=false,fullscreen=false,invertY=false,showFps=true,showProvenance=true;
 double sensitivity=1,movement=1,timeRate=30,exposure=0;
 bool bloom=true,materialDetail=true,hdr=true,compatibility=true;
 bool atmosphere=true,clouds=true,ocean=true,dust=true,modelStars=true,lensing=true,disk=true,shift=true,diskMotion=true;
};
bool validPreferences(const Preferences& p);
struct Settings {
 Camera camera;
 double jd=2451545.;
 int quality=1;
 bool automatic=false,gaia=false,physical=false,hud=true;
 Preferences prefs;
};
bool validSettings(const Settings& s);
std::optional<Settings> loadSettings(const std::filesystem::path& path);
bool saveSettings(const std::filesystem::path& path,const Settings& settings);
std::filesystem::path settingsPath();
struct QualityController {
 double average=1./60,elapsed=0;
 int update(double dt,int level,bool enabled);
};
}
