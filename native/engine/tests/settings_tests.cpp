#include "atlas/settings.hpp"
#include "atlas/terrain_worker.hpp"
#include <chrono>
#include <limits>
#include <thread>
#include <iostream>
#include <fstream>
#include <iterator>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 auto p=std::filesystem::temp_directory_path()/"ua-settings-test-v9.txt";std::filesystem::remove(p);
 Settings s;check(s.quality==2&&s.prefs.windowSize==4,"high resolution defaults");s.camera.position={1e9+.125,-2,3};s.camera.speed=4;s.automatic=true;s.quality=2;s.prefs.proceduralUniverse=false;s.prefs.fps=120;s.prefs.sensitivity=1.75;s.prefs.clouds=false;s.prefs.invertY=true;s.prefs.exposure=1.5;s.prefs.bloom=false;s.prefs.compatibility=false;s.prefs.uiScale=2.;s.prefs.fontScale=1.15;s.prefs.reflectedLight=false;s.prefs.autoExposure=false;s.prefs.nightInspection=false;s.prefs.pathTracing=true;s.prefs.pathBounces=6;s.prefs.pathScale=.75;s.prefs.starSurfaceDetail=false;s.prefs.starAnimation=false;s.prefs.starCorona=false;s.prefs.starAnimationRate=2.5;s.prefs.starActivity=1.5;s.prefs.compatibilityStars=true;s.prefs.solarSystemContrast=false;s.prefs.solarBackgroundDim=3.4;s.prefs.gpuTerrain=false;s.prefs.virtualTextures=false;s.prefs.textureCacheMiB=32;
 s.prefs.temporalAA=false;
 check(saveSettings(p,s),"save");auto t=loadSettings(p);check(t&&t->camera.position.x==s.camera.position.x&&t->quality==2&&t->automatic&&!t->prefs.proceduralUniverse&&t->prefs.fps==120&&t->prefs.sensitivity==1.75&&!t->prefs.clouds&&t->prefs.invertY&&t->prefs.exposure==1.5&&!t->prefs.bloom&&!t->prefs.compatibility&&t->prefs.uiScale==2.&&t->prefs.fontScale==1.15&&!t->prefs.reflectedLight&&!t->prefs.autoExposure&&!t->prefs.nightInspection&&t->prefs.pathTracing&&t->prefs.pathBounces==6&&t->prefs.pathScale==.75&&!t->prefs.starSurfaceDetail&&!t->prefs.starAnimation&&!t->prefs.starCorona&&t->prefs.starAnimationRate==2.5&&t->prefs.starActivity==1.5&&t->prefs.compatibilityStars&&!t->prefs.solarSystemContrast&&t->prefs.solarBackgroundDim==3.4&&!t->prefs.gpuTerrain&&!t->prefs.virtualTextures&&t->prefs.textureCacheMiB==32&&!t->prefs.temporalAA,"round trip");
 // v15 has the same preceding fields, without the temporal switch.
 {std::ifstream in(p);std::string data((std::istreambuf_iterator<char>(in)),{});in.close();
  auto last=data.find_last_of('\n',data.size()-2);data.resize(last+1);data.replace(0,std::string("UA_SETTINGS_16").size(),"UA_SETTINGS_15");
  std::ofstream out(p);out<<data;}
 check(loadSettings(p)&&loadSettings(p)->prefs.temporalAA,"v15 migration default");
 s.quality=0;check(saveSettings(p,s)&&loadSettings(p)->quality==0,"overwrite");
 ExoBookmark b;b.objectId="PG STAR -8/2/0 P1";b.source="Procedural / synthetic";b.local.position={2.1e-10,-1e-12,3e-11};b.local.yaw=.4;b.local.pitch=-.2;b.local.roll=.83;s.camera.roll=-.19;b.local.speed=1e-16;b.surface=true;s.exoplanet=b;
 check(saveSettings(p,s),"save local bookmark");auto local=loadSettings(p);
 check(local&&local->exoplanet&&local->exoplanet->objectId==b.objectId&&local->exoplanet->source==b.source&&local->exoplanet->surface&&local->exoplanet->local.position.x==b.local.position.x&&local->exoplanet->local.position.y==b.local.position.y&&local->exoplanet->local.yaw==b.local.yaw&&local->exoplanet->local.roll==b.local.roll&&local->camera.roll==s.camera.roll&&local->exoplanet->local.speed==b.local.speed,"exact local bookmark round trip");
 s.exoplanet->local.speed=0;check(!saveSettings(p,s)&&loadSettings(p)->exoplanet->local.speed==b.local.speed,"invalid local bookmark preserves saved state");
 s.exoplanet.reset();check(saveSettings(p,s)&&!loadSettings(p)->exoplanet,"clear bookmark");
 s.prefs.starActivity=3;check(!validSettings(s),"invalid stellar activity");s.prefs.starActivity=1.5;s.prefs.solarBackgroundDim=5;check(!validSettings(s),"invalid solar background dim");s.prefs.solarBackgroundDim=3.4;
 s.prefs.textureCacheMiB=3;check(!validSettings(s),"invalid cache budget");s.prefs.textureCacheMiB=32;
 s.prefs.fps=17;check(!saveSettings(p,s)&&loadSettings(p)->prefs.fps==120,"invalid preferences preserve saved file");
 {std::ofstream f(p);f<<"UA_SETTINGS_1\n0 0 0 0 0 1 2451545 1 0 0 0 1";}auto legacy=loadSettings(p);check(legacy&&!legacy->exoplanet&&legacy->prefs.proceduralUniverse&&legacy->prefs.fps==60&&legacy->prefs.clouds&&legacy->prefs.compatibility&&legacy->prefs.gpuTerrain&&legacy->prefs.virtualTextures&&legacy->prefs.textureCacheMiB==16&&!legacy->prefs.compatibilityStars&&legacy->prefs.nightInspection&&legacy->prefs.temporalAA,"v1 migration");
 {std::ofstream f(p);f<<"UA_SETTINGS_1\n0 0 0 0 0 1 2451545 9 0 0 0 1";}check(!loadSettings(p),"invalid settings");std::filesystem::remove(p);
 QualityController q;int level=2;for(int i=0;i<100;++i)level=q.update(.05,level,true);check(level==1,"quality reduction");for(int i=0;i<100;++i)level=q.update(.05,level,false);check(level==1,"manual mode");
 QualityController capped;
 level=2;
 for(int i=0;i<300;++i)level=capped.update(1./30,level,true,30);
 check(level==2,"stable 30 FPS must retain high quality");
 for(int i=0;i<100;++i)level=capped.update(.05,level,true,30);
 check(level==1,"overload at 30 FPS cap");
 for(int i=0;i<240;++i)level=capped.update(1./30,level,true,30);
 check(level==2,"recovery at 30 FPS cap");
 QualityController uncapped;
 level=uncapped.update(std::numeric_limits<double>::quiet_NaN(),2,true);
 for(int i=0;i<130;++i)level=uncapped.update(1./30,level,true,60);
 check(level==1,"invalid frame must not disable later quality reduction");
 TerrainWorker worker;auto tiles=terrainTiles({0,0,30});worker.start({tiles[0]},6371000,42,false);
 std::optional<std::vector<PatchResult>> result;for(int i=0;i<500&&!result;++i){result=worker.poll();if(!result)std::this_thread::sleep_for(std::chrono::milliseconds(2));}
 check(result&&result->size()==1&&!worker.busy(),"worker result");auto ref=buildPatch(tiles[0],6371000,42);check(result->at(0).mesh.positions==ref.positions,"worker deterministic");
 std::cout<<"Settings and worker tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
