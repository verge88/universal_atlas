#include "atlas/settings.hpp"
#include "atlas/solar.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
namespace ua {
bool validPreferences(const Preferences& p){
 return (p.fps==0||p.fps==30||p.fps==60||p.fps==120)&&p.windowSize>=0&&p.windowSize<=4
  &&std::isfinite(p.starAnimationRate)&&p.starAnimationRate>=.1&&p.starAnimationRate<=4&&std::isfinite(p.starActivity)&&p.starActivity>=0&&p.starActivity<=2
  &&std::isfinite(p.solarBackgroundDim)&&p.solarBackgroundDim>=0&&p.solarBackgroundDim<=4
  &&(p.textureCacheMiB==8||p.textureCacheMiB==16||p.textureCacheMiB==24||p.textureCacheMiB==32)
  &&p.pathBounces>=2&&p.pathBounces<=6&&std::isfinite(p.pathScale)&&p.pathScale>=.25&&p.pathScale<=1.
  &&std::isfinite(p.uiScale)&&p.uiScale>=.75&&p.uiScale<=2.5&&std::isfinite(p.fontScale)&&p.fontScale>=.75&&p.fontScale<=1.25
  &&std::isfinite(p.sensitivity)&&p.sensitivity>=.25&&p.sensitivity<=3
  &&std::isfinite(p.movement)&&p.movement>=.25&&p.movement<=3
  &&std::isfinite(p.timeRate)&&p.timeRate>=1&&p.timeRate<=365
  &&std::isfinite(p.exposure)&&p.exposure>=-3&&p.exposure<=3;
}
bool validSettings(const Settings& s){
 const auto& c=s.camera;
 if(s.exoplanet){
  const auto& b=*s.exoplanet;const auto& l=b.local;
  if(b.objectId.empty()||b.objectId.size()>512||b.source.empty()||b.source.size()>512||
     b.objectId.find_first_of("\r\n")!=std::string::npos||b.source.find_first_of("\r\n")!=std::string::npos||
     !std::isfinite(l.position.length())||l.position.length()<=0||l.position.length()>1.||
     !std::isfinite(l.yaw)||std::abs(l.yaw)>pi+1e-8||!std::isfinite(l.pitch)||std::abs(l.pitch)>pi/2||
     !std::isfinite(l.roll)||std::abs(l.roll)>pi+1e-8||!std::isfinite(l.speed)||l.speed<=0||l.speed>1e11)return false;
 }
 return validPreferences(s.prefs)&&std::isfinite(c.position.length())&&c.position.length()<=1e13&&std::isfinite(c.yaw)&&std::abs(c.yaw)<=pi+1e-8&&std::isfinite(c.pitch)&&std::abs(c.pitch)<=pi/2&&std::isfinite(c.roll)&&std::abs(c.roll)<=pi+1e-8&&std::isfinite(c.speed)&&c.speed>=1e-10&&c.speed<=1e11&&std::isfinite(s.jd)&&s.jd>=minJD&&s.jd<=maxJD&&s.quality>=0&&s.quality<=2;
}
std::optional<Settings> loadSettings(const std::filesystem::path& path){
 std::ifstream f(path);f.imbue(std::locale::classic());std::string magic;Settings s;int a,g,p,h;
 if(!(f>>magic)||(magic!="UA_SETTINGS_1"&&magic!="UA_SETTINGS_2"&&magic!="UA_SETTINGS_3"&&magic!="UA_SETTINGS_4"&&magic!="UA_SETTINGS_5"&&magic!="UA_SETTINGS_6"&&magic!="UA_SETTINGS_7"&&magic!="UA_SETTINGS_8"&&magic!="UA_SETTINGS_9"&&magic!="UA_SETTINGS_10"&&magic!="UA_SETTINGS_11"&&magic!="UA_SETTINGS_12"&&magic!="UA_SETTINGS_13"&&magic!="UA_SETTINGS_14"&&magic!="UA_SETTINGS_15"&&magic!="UA_SETTINGS_16"))return {};
 if(!(f>>s.camera.position.x>>s.camera.position.y>>s.camera.position.z>>s.camera.yaw>>s.camera.pitch>>s.camera.speed>>s.jd>>s.quality>>a>>g>>p>>h))return {};
 for(int v:{a,g,p,h})if(v!=0&&v!=1)return {};
 s.automatic=a;s.gaia=g;s.physical=p;s.hud=h;
 if(magic=="UA_SETTINGS_2"||magic=="UA_SETTINGS_3"||magic=="UA_SETTINGS_4"||magic=="UA_SETTINGS_5"||magic=="UA_SETTINGS_6"||magic=="UA_SETTINGS_7"||magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){
  auto& v=s.prefs;int vs,full,inv,fps,prov,air,cloud,sea,dust,stars,lens,disk,shift,motion;
  if(!(f>>v.fps>>v.windowSize>>vs>>full>>inv>>fps>>prov>>v.sensitivity>>v.movement>>v.timeRate>>air>>cloud>>sea>>dust>>stars>>lens>>disk>>shift>>motion))return {};
  for(int x:{vs,full,inv,fps,prov,air,cloud,sea,dust,stars,lens,disk,shift,motion})if(x!=0&&x!=1)return {};
  v.vsync=vs;v.fullscreen=full;v.invertY=inv;v.showFps=fps;v.showProvenance=prov;
  v.atmosphere=air;v.clouds=cloud;v.ocean=sea;v.dust=dust;v.modelStars=stars;v.lensing=lens;v.disk=disk;v.shift=shift;v.diskMotion=motion;
 }
 if(magic=="UA_SETTINGS_3"||magic=="UA_SETTINGS_4"||magic=="UA_SETTINGS_5"||magic=="UA_SETTINGS_6"||magic=="UA_SETTINGS_7"||magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int bloom,detail,hdr;if(!(f>>s.prefs.exposure>>bloom>>detail>>hdr))return {};for(int v:{bloom,detail,hdr})if(v!=0&&v!=1)return {};s.prefs.bloom=bloom;s.prefs.materialDetail=detail;s.prefs.hdr=hdr;}
 if(magic=="UA_SETTINGS_4"||magic=="UA_SETTINGS_5"||magic=="UA_SETTINGS_6"||magic=="UA_SETTINGS_7"||magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int safe;if(!(f>>safe)||(safe!=0&&safe!=1))return {};s.prefs.compatibility=safe;}
 if(magic=="UA_SETTINGS_5"||magic=="UA_SETTINGS_6"||magic=="UA_SETTINGS_7"||magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int reflected,exposure;if(!(f>>s.prefs.uiScale>>s.prefs.fontScale>>reflected>>exposure)||(reflected!=0&&reflected!=1)||(exposure!=0&&exposure!=1))return {};s.prefs.reflectedLight=reflected;s.prefs.autoExposure=exposure;}
 if(magic=="UA_SETTINGS_6"||magic=="UA_SETTINGS_7"||magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int enabled;if(!(f>>enabled>>s.prefs.pathBounces>>s.prefs.pathScale)||(enabled!=0&&enabled!=1))return {};s.prefs.pathTracing=enabled;}
 if(magic=="UA_SETTINGS_7"||magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int detail,motion,corona;if(!(f>>detail>>motion>>corona>>s.prefs.starAnimationRate>>s.prefs.starActivity))return {};for(int v:{detail,motion,corona})if(v!=0&&v!=1)return {};s.prefs.starSurfaceDetail=detail;s.prefs.starAnimation=motion;s.prefs.starCorona=corona;}
 if(magic=="UA_SETTINGS_8"||magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int contrast;if(!(f>>contrast>>s.prefs.solarBackgroundDim)||(contrast!=0&&contrast!=1))return {};s.prefs.solarSystemContrast=contrast;}
 if(magic=="UA_SETTINGS_9"||magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int gpu;if(!(f>>gpu)||(gpu!=0&&gpu!=1))return {};s.prefs.gpuTerrain=gpu;}
 if(magic=="UA_SETTINGS_10"||magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int enabled;if(!(f>>enabled>>s.prefs.textureCacheMiB)||(enabled!=0&&enabled!=1))return {};s.prefs.virtualTextures=enabled;}
 if(magic=="UA_SETTINGS_11"||magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int safeStars;if(!(f>>safeStars)||(safeStars!=0&&safeStars!=1))return {};s.prefs.compatibilityStars=safeStars;}
 if(magic=="UA_SETTINGS_12"||magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int fill;if(!(f>>fill)||(fill!=0&&fill!=1))return {};s.prefs.nightInspection=fill;}
 if(magic=="UA_SETTINGS_13"||magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){int generated;if(!(f>>generated)||(generated!=0&&generated!=1))return {};s.prefs.proceduralUniverse=generated;}
 if(magic=="UA_SETTINGS_14"||magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){
  int has;if(!(f>>has)||(has!=0&&has!=1))return {};
  if(has){
   ExoBookmark b;int ground;
   if(!(f>>std::quoted(b.objectId)>>std::quoted(b.source)>>ground>>b.local.position.x>>b.local.position.y>>b.local.position.z>>b.local.yaw>>b.local.pitch>>b.local.speed)||(ground!=0&&ground!=1))return {};
   b.surface=ground;s.exoplanet=std::move(b);
  }
 }
 if(magic=="UA_SETTINGS_15"||magic=="UA_SETTINGS_16"){if(!(f>>s.camera.roll))return {};if(s.exoplanet&&!(f>>s.exoplanet->local.roll))return {};}
 if(magic=="UA_SETTINGS_16"){int aa;if(!(f>>aa)||(aa!=0&&aa!=1))return {};s.prefs.temporalAA=aa;}
 f>>std::ws;if(!f.eof()||!validSettings(s))return {};return s;
}
bool saveSettings(const std::filesystem::path& path,const Settings& s){
 if(!validSettings(s))return false;
 std::error_code ec;if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path(),ec);if(ec)return false;
 auto tmp=path;tmp+=".tmp";
 {std::ofstream f(tmp,std::ios::trunc);f.imbue(std::locale::classic());auto c=s.camera;
 f<<"UA_SETTINGS_16\n"<<std::setprecision(17)<<c.position.x<<' '<<c.position.y<<' '<<c.position.z<<' '<<c.yaw<<' '<<c.pitch<<' '<<c.speed<<' '<<s.jd<<' '<<s.quality<<' '<<s.automatic<<' '<<s.gaia<<' '<<s.physical<<' '<<s.hud<<'\n';
 const auto& p=s.prefs;f<<p.fps<<' '<<p.windowSize<<' '<<p.vsync<<' '<<p.fullscreen<<' '<<p.invertY<<' '<<p.showFps<<' '<<p.showProvenance<<' '<<p.sensitivity<<' '<<p.movement<<' '<<p.timeRate<<' '<<p.atmosphere<<' '<<p.clouds<<' '<<p.ocean<<' '<<p.dust<<' '<<p.modelStars<<' '<<p.lensing<<' '<<p.disk<<' '<<p.shift<<' '<<p.diskMotion<<'\n';
 f<<p.exposure<<' '<<p.bloom<<' '<<p.materialDetail<<' '<<p.hdr<<'\n'<<p.compatibility<<'\n'<<p.uiScale<<' '<<p.fontScale<<' '<<p.reflectedLight<<' '<<p.autoExposure<<'\n'<<p.pathTracing<<' '<<p.pathBounces<<' '<<p.pathScale<<'\n'<<p.starSurfaceDetail<<' '<<p.starAnimation<<' '<<p.starCorona<<' '<<p.starAnimationRate<<' '<<p.starActivity<<'\n'<<p.solarSystemContrast<<' '<<p.solarBackgroundDim<<'\n'<<p.gpuTerrain<<'\n'<<p.virtualTextures<<' '<<p.textureCacheMiB<<'\n'<<p.compatibilityStars<<'\n'<<p.nightInspection<<'\n'<<p.proceduralUniverse<<'\n';
 f<<bool(s.exoplanet)<<'\n';if(s.exoplanet){const auto& b=*s.exoplanet;const auto& l=b.local;f<<std::quoted(b.objectId)<<' '<<std::quoted(b.source)<<' '<<b.surface<<' '<<l.position.x<<' '<<l.position.y<<' '<<l.position.z<<' '<<l.yaw<<' '<<l.pitch<<' '<<l.speed<<'\n';}
 f<<c.roll<<'\n';if(s.exoplanet)f<<s.exoplanet->local.roll<<'\n';f<<p.temporalAA<<'\n';
 f.close();if(!f)return false;}
 std::filesystem::rename(tmp,path,ec);if(!ec)return true;
 // Preserve existing settings if replacement fails (e.g. permissions).
 std::filesystem::remove(tmp,ec);return false;
}
std::filesystem::path settingsPath(){
#ifdef _WIN32
 if(const char* p=std::getenv("LOCALAPPDATA"))return std::filesystem::path(p)/"UniversalAtlas"/"settings.txt";
#elif defined(__APPLE__)
 if(const char* p=std::getenv("HOME"))return std::filesystem::path(p)/"Library"/"Application Support"/"UniversalAtlas"/"settings.txt";
#else
 if(const char* p=std::getenv("XDG_CONFIG_HOME"))return std::filesystem::path(p)/"universal-atlas"/"settings.txt";
 if(const char* p=std::getenv("HOME"))return std::filesystem::path(p)/".config"/"universal-atlas"/"settings.txt";
#endif
 return "universal-atlas-settings.txt";
}
int QualityController::update(double dt,int level,bool enabled,int fpsLimit){
 if(!enabled){elapsed=0;average=1./60;return level;}
 if(!std::isfinite(dt)||dt<=0)return level;
 dt=std::clamp(dt,.001,1.);average+=.035*(dt-average);elapsed+=dt;
 if(elapsed<4)return level;
 elapsed=0;
 // Allow frame pacing jitter at the 30 FPS cap. Keep the existing 60 FPS policy otherwise.
 const bool capped30=fpsLimit==30;
 if(average>1./(capped30?26:32)&&level>0)return level-1;
 if(average<1./(capped30?29:58)&&level<2)return level+1;
 return level;
}
}
