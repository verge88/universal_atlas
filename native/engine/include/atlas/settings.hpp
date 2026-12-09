#pragma once
#include "atlas/core.hpp"
namespace ua {
struct Settings {
 Camera camera;
 double jd=2451545.;
 int quality=1;
 bool automatic=false,gaia=false,physical=false,hud=true;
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
