#include "atlas/ui_font.hpp"
#include "atlas/core.hpp"
#include "atlas/solar.hpp"
#include "atlas/renderer.hpp"
#include "atlas/universe.hpp"
#include "atlas/procedural.hpp"
#include "atlas/deep_gpu.hpp"
#include "atlas/black_hole_gpu.hpp"
#include "atlas/settings.hpp"
#include "atlas/settings_menu.hpp"
#include "atlas/hdr.hpp"
#include "atlas/body_visual.hpp"
#include "atlas/lighting.hpp"
#include "atlas/stellar.hpp"
#include "atlas/exoplanet.hpp"
#include "atlas/navigation.hpp"
#include "atlas/planet_flight.hpp"
#include "atlas/object_inspector.hpp"
#include "atlas/system_model.hpp"
#include "atlas/exo_surface.hpp"
#include "atlas/stellar_surface.hpp"
#include "atlas/path_gpu.hpp"
#include "atlas/minor.hpp"
#include "atlas/additional_visual.hpp"
#include "atlas/gaia_pages.hpp"
#include "atlas/solar_visibility.hpp"
#include "atlas/materials.hpp"
#include "atlas/scientific_maps.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <algorithm>
#include <iterator>
#include <chrono>
#include <thread>
#include <future>
#include <iostream>
#include <string>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cstdarg>
#include <mutex>
#include <unordered_set>
#include <unordered_map>
using namespace ua;
#ifdef _WIN32
// Windows hybrid graphics hints, recognized by NVIDIA Optimus and AMD switchable graphics.
extern "C" { __declspec(dllexport) unsigned long NvOptimusEnablement=1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance=1; }
#endif
struct ExoTransitionTarget {
 RenderTexture2D target{};
 ~ExoTransitionTarget(){if(target.id)UnloadRenderTexture(target);}
 bool begin(int w,int h){
  if(!target.id||target.texture.width!=w||target.texture.height!=h){
   if(target.id)UnloadRenderTexture(target);target=LoadRenderTexture(w,h);
   if(!IsRenderTextureValid(target)){if(target.id)UnloadRenderTexture(target);target={};return false;}
   SetTextureFilter(target.texture,TEXTURE_FILTER_BILINEAR);
  }
  BeginTextureMode(target);ClearBackground(BLACK);return true;
 }
 void end(double opacity){
  EndTextureMode();DrawTexturePro(target.texture,{0,0,float(target.texture.width),-float(target.texture.height)},{0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,Color{255,255,255,static_cast<unsigned char>(std::lround(255*std::clamp(opacity,0.,1.)))});
 }
};
// Camera-near precipitation is an illustrative screen-space particle layer.
static void drawPrecipitation(const SurfaceCamera& view,const PlanetEffects& e,double animation){
 if(!e.climate.enabled||!e.atmosphere||!e.clouds||view.altitude()>3000.)return;
 double fade=std::exp(-std::max(0.,view.altitude())/900.);
 int w=GetRenderWidth(),h=GetRenderHeight();
 double rain=e.localWeather.rain*fade,snow=e.localWeather.snow*fade;
 double wind=e.localWeather.wind.dot(view.forward().cross(view.viewUp()).unit());
 auto fract=[](double x){return x-std::floor(x);};
 auto particles=[&](double amount,bool frozen){
  int count=int(amount*(e.scatterQuality==0?180:e.scatterQuality==1?380:720));
  for(int i=0;i<count;++i){
   double q=fract(std::sin(i*127.1+13.7)*43758.5453),r=fract(std::sin(i*311.7+7.3)*19471.31);
   double speed=frozen?.14+.13*q:1.2+.65*q;
   double y=fract(r+animation*speed)*h,x=fract(q+animation*wind*(frozen?.003:.0015))*w;
   float alpha=float(std::clamp(amount*.52,0.,.65));
   if(frozen)DrawCircleV({float(x),float(y)},float(1.1+1.6*q),Fade(Color{225,235,247,255},alpha));
   else DrawLineEx({float(x),float(y)},{float(x+wind*.22),float(y+9+q*12)},1.2f,Fade(Color{155,181,205,255},alpha));
  }
 };
 particles(rain,false);particles(snow,true);
}
static std::ofstream diagnostic;
static std::mutex diagnosticMutex;
static void logMessage(int level,const char* format,va_list args){
 char buf[4096];std::vsnprintf(buf,sizeof(buf),format,args);std::lock_guard<std::mutex> lock(diagnosticMutex);std::cerr<<level<<": "<<buf<<'\n';if(diagnostic){diagnostic<<level<<": "<<buf<<'\n';diagnostic.flush();}
}
static Rectangle menuButton(int w,int i){return {float(w-154),float(42+i*29),142,25};}
static bool button(Rectangle rect,const char* text,float zoom=1,double font=1){
 auto p=GetMousePosition();bool hover=CheckCollisionPointRec({p.x/zoom,p.y/zoom},rect);
 DrawRectangleRec(rect,hover?Color{42,75,105,255}:Color{17,34,53,245});DrawRectangleLinesEx(rect,1,Color{62,91,120,255});
 ua::drawUiText(text,int(rect.x)+8,int(rect.y)+6,int(std::round(13*font)),RAYWHITE);
 return hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
static std::string units(double pc){
 if(pc<.001)return TextFormat("%.4g AU",pc*pcAu);
 if(pc>=1e6)return TextFormat("%.4g Mpc",pc/1e6);
 return TextFormat("%.4g pc",pc);
}
int main(int argc,char** argv){
 std::filesystem::path catalogPath=std::filesystem::path(GetApplicationDirectory())/"data"/"catalog.tsv";
 std::filesystem::path gaiaDir,gaiaPage,exportMap;std::string exportId;int exportWidth=8192;
 bool check=false,checkIndex=false,observedOnly=false,safeLaunch=false,inputTest=false,safeStars=false,starFallbackTest=false,starOcclusionTest=false,starAnimationTest=false,terrainGpuTest=false,colorPageTest=false,orbitalOcclusionTest=false,galaxyRegression=false,solarApproachTest=false,materialGpuTest=false,exoGpuTest=false,vegetationTest=false,temporalTest=false;int smoke=0;
 try{
  for(int i=1;i<argc;++i){std::string a=argv[i];if(a=="--catalog"&&i+1<argc)catalogPath=argv[++i];else if(a=="--gaia-dir"&&i+1<argc)gaiaDir=argv[++i];else if(a=="--gaia-page"&&i+1<argc)gaiaPage=argv[++i];else if(a=="--export-exo-map"&&i+3<argc){exportId=argv[++i];exportWidth=std::stoi(argv[++i]);exportMap=argv[++i];if(exportWidth!=8192&&exportWidth!=16384&&exportWidth!=2048&&exportWidth!=4096)throw std::runtime_error("Map width must be 2048, 4096, 8192 or 16384");}else if(a=="--check-data")check=true;else if(a=="--check-index"){check=true;checkIndex=true;}else if(a=="--observed-only")observedOnly=true;else if(a=="--safe-mode")safeLaunch=true;else if(a=="--input-test")inputTest=true;else if(a=="--safe-stars")safeStars=true;else if(a=="--star-fallback-test")starFallbackTest=true;else if(a=="--star-occlusion-test")starOcclusionTest=true;else if(a=="--star-animation-test")starAnimationTest=true;else if(a=="--terrain-gpu-test")terrainGpuTest=true;else if(a=="--surface-pages-test")colorPageTest=true;else if(a=="--orbital-occlusion-test")orbitalOcclusionTest=true;else if(a=="--galaxy-regression")galaxyRegression=true;else if(a=="--solar-approach-test")solarApproachTest=true;else if(a=="--material-gpu-test")materialGpuTest=true;else if(a=="--exo-surface-test")exoGpuTest=true;else if(a=="--vegetation-test")vegetationTest=true;else if(a=="--temporal-test")temporalTest=true;else if(a=="--smoke"&&i+1<argc)smoke=std::stoi(argv[++i]);else throw std::runtime_error("Usage: UniversalAtlas [--catalog path] [--gaia-dir path] [--gaia-page file] [--check-data] [--check-index] [--observed-only] [--safe-mode] [--safe-stars] [--smoke frames]");}
  if(!check){std::error_code ec;auto dir=settingsPath().parent_path();if(!dir.empty())std::filesystem::create_directories(dir,ec);diagnostic.open(dir/"atlas.log",std::ios::trunc);SetTraceLogCallback(logMessage);TraceLog(LOG_INFO,"Universal Atlas Native 0.11.7 startup");}
  const auto loadStart=std::chrono::steady_clock::now();
  auto objects=loadCatalog(catalogPath);
  if(!gaiaPage.empty()){auto page=loadCatalog(gaiaPage,100000);for(const auto& o:page)if(!isGaia(o))throw std::runtime_error("Not a Gaia star page");std::erase_if(objects,[](const auto& o){return isGaia(o);});objects.insert(objects.end(),std::make_move_iterator(page.begin()),std::make_move_iterator(page.end()));}
  GaiaPages gaiaArchive(gaiaDir.empty()?catalogPath.parent_path()/"gaia":gaiaDir);
  auto extraPath=catalogPath.parent_path()/"deep-objects.tsv";
  if(std::filesystem::exists(extraPath)){
   auto extra=loadCatalog(extraPath);std::unordered_set<std::string> ids;
   for(const auto& o:objects)ids.insert(o.id);
   for(auto& o:extra)if(ids.insert(o.id).second)objects.push_back(std::move(o));
  }
  const auto minor=loadMinor(catalogPath.parent_path()/"minor-bodies.tsv");
  const auto minorStart=objects.size();for(const auto& orbit:minor)objects.push_back(minorObject(orbit,j2000));
  const auto minorShapeRoot=std::filesystem::path(GetApplicationDirectory())/"data"/"minor-shapes";
  std::vector<double> minorBounds;minorBounds.reserve(minor.size());
  for(std::size_t i=0;i<minor.size();++i)minorBounds.push_back(minorApproachBound(objects[minorStart+i],minorShapeRoot));
  std::vector<std::size_t> extraIds;for(std::size_t i=0;i<objects.size();++i)if(isMinor(objects[i].kind))extraIds.push_back(i);
  std::cout<<"Small bodies: "<<minor.size()<<"; additional objects: "<<extraIds.size()<<"\n";
  std::string dataStatus="Catalog provenance: local/unknown";std::ifstream provenance(catalogPath.parent_path()/"catalog-status.txt");if(provenance)std::getline(provenance,dataStatus);
  std::array<std::size_t,kindCount> typeCounts{};
  for(const auto& o:objects)++typeCounts[int(o.kind)];
  for(int kind=0;kind<kindCount;++kind)std::cout<<kindName(Kind(kind))<<": "<<typeCounts[kind]<<"\n";
  std::cout<<"Native catalog: "<<objects.size()<<" records\n";
  if(check&&!checkIndex)return 0;
  const auto observedCount=objects.size();
  ProceduralCounts generatedCounts;
  if(!observedOnly){
   auto model=generateUniverse(objects,proceduralSeed,false);generatedCounts=model.counts;
   objects.reserve(objects.size()+model.objects.size());
   objects.insert(objects.end(),std::make_move_iterator(model.objects.begin()),std::make_move_iterator(model.objects.end()));
  }
  std::cout<<"Procedural (not observed): "<<generatedCounts.total()<<" | stars "<<generatedCounts.stars
           <<" | galaxies "<<generatedCounts.galaxies<<" | planets "<<generatedCounts.planets
           <<" | nebulae "<<generatedCounts.nebulae<<" | clusters "<<generatedCounts.clusters<<"\n";
  if(!exportMap.empty()){
   auto it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return o.kind==Kind::exoplanet&&o.id==exportId;});
   if(it==objects.end())throw std::runtime_error("Exoplanet ID not found in resident catalog");
   if(std::filesystem::exists(exportMap))throw std::runtime_error("Refusing to overwrite an existing export");
   auto temporary=exportMap;temporary+=".part";if(std::filesystem::exists(temporary))throw std::runtime_error("Temporary export already exists");
   try{std::ofstream file(temporary,std::ios::binary);if(!file)throw std::runtime_error("Cannot open export path");
    writeExoColorMap(exoplanetSurface(*it),exportWidth,file);file.close();if(!file)throw std::runtime_error("Cannot finalize export");
    std::filesystem::rename(temporary,exportMap);
   }catch(...){std::error_code ec;std::filesystem::remove(temporary,ec);throw;}
   std::cout<<"Exported synthetic map "<<exportId<<": "<<exportWidth<<"x"<<exportWidth/2<<" PPM\n";return 0;
  }
  if(checkIndex){
   using Clock=std::chrono::steady_clock;
   auto ms=[](auto duration){return std::chrono::duration<double,std::milli>(duration).count();};
   const auto indexStart=Clock::now();
   const SpatialIndex index(objects),modelIndex(objects,true);
   const auto indexEnd=Clock::now();
   std::cout<<"Catalog load and preparation ms: "<<ms(indexStart-loadStart)<<"\n";
   std::cout<<"Spatial index build ms: "<<ms(indexEnd-indexStart)<<"; nodes: "<<index.nodeCount()<<"\n";
   if(!observedOnly&&(!generatedCounts.total()||!modelIndex.nodeCount()))throw std::runtime_error("Procedural population missing");
   if(index.nodeCount()==0)throw std::runtime_error("Empty spatial index");
   const bool hasGaia=std::any_of(objects.begin(),objects.end(),isGaia);
   for(bool useGaia:{false,true}){
    if(useGaia&&!hasGaia)continue;
    for(std::size_t budget:{4096u,32768u,131072u}){
     std::vector<double> timings;
     std::size_t maximum=0,total=0;
     for(Vec position:{Vec{},Vec{0,0,-10000},Vec{0,0,-1e9}}){
      for(Vec direction:{Vec{1,0,0},Vec{-1,0,0},Vec{0,1,0},Vec{0,-1,0},Vec{0,0,1},Vec{0,0,-1}}){
       ua::Camera camera;camera.position=position;camera.lookAt(position+direction);
       const auto begin=Clock::now();
       auto selection=selectCombined(index,observedOnly?nullptr:&modelIndex,camera,Mode::universe,useGaia,0,1920,1080,budget);
       timings.push_back(ms(Clock::now()-begin));
       if(selection.indices.size()>budget)throw std::runtime_error("Spatial budget exceeded");
       std::unordered_set<std::size_t> unique;
       unique.reserve(selection.indices.size());
       for(auto id:selection.indices){
        if(id>=objects.size()||!unique.insert(id).second)throw std::runtime_error("Invalid or duplicate spatial ID");
        if(!inLayer(objects[id],Mode::universe,useGaia,0)||objects[id].kind==Kind::exoplanet||isMinor(objects[id].kind))
         throw std::runtime_error("Wrong object in photographic sky layer");
       }
       if(selectCombined(index,observedOnly?nullptr:&modelIndex,camera,Mode::universe,useGaia,0,1920,1080,budget).indices!=selection.indices)
        throw std::runtime_error("Spatial selection is not deterministic");
       maximum=std::max(maximum,selection.indices.size());total+=selection.indices.size();
      }
     }
     if(!total)throw std::runtime_error("Spatial selection returned no catalog objects");
     std::sort(timings.begin(),timings.end());
     const auto p95=std::size_t(std::ceil(.95*timings.size()))-1;
     std::cout<<"Spatial selection "<<(useGaia?"Gaia":"HYG/AT-HYG")<<" budget "<<budget
              <<": median ms "<<timings[timings.size()/2]<<"; p95 ms "<<timings[p95]
              <<"; max ms "<<timings.back()<<"; max points "<<maximum<<"\n";
    }
   }
   if(!observedOnly){
    const auto started=Clock::now();
    SectorStream stream(objects,proceduralSeed,false);Vec observer=cartesian(266.4051,-28.936175,3000.);
    stream.update(observer);auto fine=stream.population();auto lod=stream.hierarchy(observer,2048);
    if(stream.residentCount()>sectorResidentLimit||fine.counts.stars>sectorResidentLimit*sectorStarLimit||lod.cells.size()>2048||lod.virtualStars<1e9||lod.points.empty()||std::abs(lod.virtualStars-lod.localStars-lod.representedStars)>lod.virtualStars*1e-9)throw std::runtime_error("Galaxy hierarchy validation failed");
    std::cout<<"Galaxy LOD: "<<lod.virtualStars<<" virtual stars; "<<lod.cells.size()<<" cells; "<<lod.points.size()<<" proxies; "<<fine.counts.stars<<" local stars; preparation ms "<<ms(Clock::now()-started)<<"\n";
   }
   std::cout<<"Full catalog spatial index validation passed\n";
   return 0;
  }
  if(check)return 0;
  std::unordered_map<std::string,std::vector<std::size_t>> exoplanetSystems;
  for(std::size_t i=0;i<objects.size();++i){const auto& o=objects[i];if((o.kind==Kind::exoplanet||o.localBody)&&!o.hostName.empty()&&o.orbitAu>0)exoplanetSystems[o.hostName].push_back(i);}
  const bool athygAvailable=std::any_of(objects.begin(),objects.end(),[](const Object& o){return o.source.starts_with("AT-HYG");});
  const SpatialIndex spatial(objects),proceduralSpatial(objects,true);const auto emitters=brightestEmitters(objects);TraceLog(LOG_INFO,"Known stellar light sources: %zu",emitters.size());const bool gaiaAvailable=gaiaArchive.available()||std::any_of(objects.begin(),objects.end(),isGaia);
   const std::string gaiaSampleLabel=std::any_of(objects.begin(),objects.end(),[](const Object& o){return o.source=="ESA Gaia DR4";})?"Gaia DR4 sample":"Gaia DR3 sample";
  std::cout<<"Spatial index: "<<spatial.nodeCount()<<" nodes; Gaia: "<<(gaiaAvailable?"available":"not included")<<"\n";
  SetConfigFlags(FLAG_WINDOW_RESIZABLE);InitWindow(smoke>0||inputTest||starFallbackTest||starOcclusionTest||starAnimationTest||terrainGpuTest||colorPageTest||orbitalOcclusionTest||galaxyRegression||solarApproachTest||materialGpuTest||exoGpuTest||vegetationTest||temporalTest?720:safeLaunch?1280:3000,smoke>0||inputTest||starFallbackTest||starOcclusionTest||starAnimationTest||terrainGpuTest||colorPageTest||orbitalOcclusionTest||galaxyRegression||solarApproachTest||materialGpuTest||exoGpuTest||vegetationTest||temporalTest?480:safeLaunch?800:2000,"Universal Atlas Native 0.11.7");if(!IsWindowReady())return 3;
   ua::loadUiFont();
  SetWindowMinSize(700,480);SetTargetFPS(60);SetExitKey(KEY_NULL);
  StarGpu::forceCompatibility(safeLaunch||safeStars||starFallbackTest);
  if(temporalTest){
   bool ok=true;
   {PlanetHdr hdr;TemporalKey key;key.position={1,0,0};key.radius=1.;key.forward={0,0,1};key.up={0,1,0};
    for(int i=0;i<5;++i){
     BeginDrawing();ClearBackground(BLACK);bool active=hdr.begin(320,180);ok=ok&&active;
     if(active){
      if(i==4)key.position.x+=1.;
      auto jitter=hdr.temporal(key,true);
      DrawRectangleRec({80.f-float(jitter[0]),40.f-float(jitter[1]),160.f,100.f},i==4?BLUE:RED);
      hdr.end(0,false);
      ok=ok&&hdr.temporalFrames()==unsigned(i==4?1:i+1);
     }
     rlDrawRenderBatchActive();Image im=LoadImageFromScreen();
     if(!im.data)ok=false;else{auto pixel=GetImageColor(im,im.width/2,im.height/2);ok=ok&&(i==4?pixel.b>pixel.r+20:pixel.r>pixel.b+20);UnloadImage(im);}
     EndDrawing();
    }
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Temporal HDR regression");
   TraceLog(LOG_INFO,"Temporal HDR pixels and reset validated");return 0;
  }
  if(vegetationTest){
   bool ok=false;
   {
    ExoSurface model;model.seed=42;model.biome=ExoBiome::temperate;
    SurfaceCamera local;local.reset(model.radiusM,model.seed);local.dem=exoElevation(model);local.ocean=true;
    Vec site{};for(int i=0;i<4096;++i){auto d=cartesian(std::fmod(i*137.507764,360.),-65.+130.*i/4095.,1.);
     if(model.region(d)==ExoRegion::forestlike&&model.waterDepth(d,model.height(d))==0.){site=d;break;}}
    if(site.length()==0)throw std::runtime_error("No vegetation test site");
    local.position=site*(model.radiusM+model.height(site)+25.);local.pitch=-pi/2+.03;
    PlanetEffects effects;effects.exoplanet=model;effects.actualSun=site;effects.hdr=false;effects.atmosphere=false;effects.scatterQuality=2;
    VegetationGpu vegetation;auto target=LoadRenderTexture(720,480);if(!IsRenderTextureValid(target))throw std::runtime_error("Vegetation test framebuffer unavailable");
    Camera3D view{};auto f=local.forward(),u=local.viewUp();view.target={float(f.x),float(f.y),float(f.z)};view.up={float(u.x),float(u.y),float(u.z)};view.fovy=60;view.projection=CAMERA_PERSPECTIVE;
    for(int frame=0;frame<500&&!vegetation.count();++frame){
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);BeginMode3D(view);vegetation.draw(local,1.,effects);EndMode3D();EndTextureMode();EndDrawing();
     if(!vegetation.count())std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Image image=LoadImageFromTexture(target.texture);std::size_t changed=0;
    if(image.data){for(int y=0;y<480;y+=2)for(int x=0;x<720;x+=2){auto p=GetImageColor(image,x,y);if(p.r>3||p.g>3||p.b>3)++changed;}UnloadImage(image);}
    ok=vegetation.count()>0&&changed>10;
    TraceLog(LOG_INFO,"Vegetation pixels: %zu / props: %zu",changed,vegetation.count());
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Vegetation GPU regression");
   TraceLog(LOG_INFO,"Procedural vegetation pixels validated");return 0;
  }
  if(exoGpuTest){
   bool ok=true;
   {
    Object planet;planet.kind=Kind::exoplanet;planet.radiusKm=6371;planet.hostRadiusKm=695700;planet.temperatureK=5772;planet.orbitAu=1.;planet.position={0,0,10};
    for(int i=0;i<512;++i){planet.id="Cloud fixture "+std::to_string(i);if(exoplanetSurface(planet).biome==ExoBiome::ocean)break;}
    auto model=exoplanetSurface(planet);if(model.biome!=ExoBiome::ocean)throw std::runtime_error("Missing ocean fixture");
    const double r=model.radiusM/metresPerPc;
    ua::Camera cam;cam.position=planet.position+Vec{0,0,-3*r};cam.lookAt(planet.position);
    Vec lamp=planet.position+Vec{.25,.25,-1};
    RenderTexture2D target=LoadRenderTexture(720,480);if(!IsRenderTextureValid(target))throw std::runtime_error("Exoplanet test framebuffer unavailable");
    AdditionalGpu gpu;TerrainGpu terrain;SurfaceCamera local;local.reset(model.radiusM,model.seed);local.dem=exoElevation(model);local.ocean=true;
    enterExoFrame(local,{0,0,-1.23*r},{0,0,1});
    PlanetEffects effects;effects.exoplanet=model;effects.profile=model.atmosphereProfile();effects.actualSun=(lamp-planet.position).unit();effects.compatibility=false;effects.gpuTerrain=true;effects.hdr=false;effects.materialDetail=false;effects.clock=0.;effects.cloudSamples=40;
    auto readback=[&]{
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("Exoplanet readback unavailable");
     std::vector<unsigned char> data;data.reserve(720*480*3);
     for(int y=0;y<480;y+=2)for(int x=0;x<720;x+=2){auto p=GetImageColor(im,x,y);data.insert(data.end(),{p.r,p.g,p.b});}
     UnloadImage(im);return data;
    };
    auto orbital=[&](bool clouds){BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);bool drawn=gpu.draw(planet,cam,720,480,0,true,{},j2000,lamp,true,clouds,2);EndTextureMode();EndDrawing();if(!drawn)throw std::runtime_error("Exoplanet orbital shader unavailable");return readback();};
    auto surfaceFrame=[&](bool clouds){effects.clouds=clouds;BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);terrain.draw(local,6,effects);EndTextureMode();EndDrawing();return readback();};
    auto different=[](const auto& a,const auto& b){std::size_t changed=0;for(std::size_t i=0;i<a.size();++i)if(std::abs(int(a[i])-int(b[i]))>3)++changed;return changed;};
    auto clear=orbital(false),cloudy=orbital(true),repeat=orbital(true);
    auto groundClear=surfaceFrame(false),groundCloudy=surfaceFrame(true);
    auto orbitalChanged=different(clear,cloudy),surfaceChanged=different(groundClear,groundCloudy);
    TraceLog(LOG_INFO,"Exoplanet weather pixels: orbit=%zu, terrain=%zu, deterministic=%d",orbitalChanged,surfaceChanged,int(cloudy==repeat));
    auto ringFrame=[&](bool enabled){BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);gpu.draw(planet,cam,720,480,0,true,{},j2000,lamp,false,false,2);bool valid=!enabled||gpu.drawRing(planet.position,r,1.5*r,2.4*r,Vec{0,1,1}.unit(),(lamp-planet.position).unit(),cam,720,480,0);EndTextureMode();EndDrawing();if(!valid)throw std::runtime_error("Ring shader unavailable");return readback();};
    auto noRing=ringFrame(false),withRing=ringFrame(true);auto ringChanged=different(noRing,withRing);
    TraceLog(LOG_INFO,"Ring optical-depth pixels: %zu",ringChanged);
    ok=orbitalChanged>30&&surfaceChanged>30&&cloudy==repeat&&terrain.gpuActive()&&ringChanged>30;
    // The resolved mesh renders on the same background at both sides of
    // the former transition. A corner outside the disc must survive.
    effects.compositeSky=true;effects.atmosphere=false;effects.clouds=false;effects.surfaceScatter=false;
    for(double ratio:{4.,1.31,1.29}){
     enterExoFrame(local,{0,0,-ratio*r},{0,0,1},{0,1,0});
     BeginDrawing();BeginTextureMode(target);ClearBackground(Color{43,71,97,255});terrain.draw(local,6,effects);EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);if(!im.data){ok=false;continue;}
     auto mid=GetImageColor(im,360,240);ok=ok&&(mid.r!=43||mid.g!=71||mid.b!=97);
     if(ratio==4.){auto corner=GetImageColor(im,0,0);ok=ok&&corner.r==43&&corner.g==71&&corner.b==97;}
     UnloadImage(im);
    }
    TraceLog(LOG_INFO,"Unified planet background and former transition pixels checked");
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Exoplanet cloud GPU regression");
   TraceLog(LOG_INFO,"Exoplanet orbital and terrain cloud pixels validated");return 0;
  }
  if(materialGpuTest){
   bool ok=true;
   {
    PlanetShaders shaders;SurfaceCamera camera;camera.reset(1000,42);
    camera.dem=std::make_shared<const ElevationGrid>(4,2,std::vector<std::int16_t>(8,0));
    camera.position={1004,0,0};camera.pitch=-pi/2+.03;
    PlanetEffects effects;effects.profile=0;effects.compatibility=false;effects.gpuTerrain=true;effects.materialDetail=true;effects.atmosphere=false;effects.clouds=false;effects.hdr=false;effects.actualSun=Vec{1,.4,.2}.unit();
    shaders.update(camera,effects);Material material=LoadMaterialDefault();shaders.bindMaterials(material);
    const auto cpu=buildMaterialAtlas();
    for(int channel=0;channel<2;++channel){
     auto tex=material.maps[channel?MATERIAL_MAP_OCCLUSION:MATERIAL_MAP_ROUGHNESS].texture;
     if(!tex.id||tex.width!=materialWidth||tex.height!=materialHeight){ok=false;continue;}
     Image im=LoadImageFromTexture(tex);if(!im.data){ok=false;continue;}
     const auto& expected=channel?cpu.response:cpu.color;
     for(int y=0;y<materialHeight;y+=7)for(int x=0;x<materialWidth;x+=11){
      auto p=GetImageColor(im,x,y);std::size_t i=(std::size_t(y)*materialWidth+x)*4;
      ok=ok&&p.r==expected[i]&&p.g==expected[i+1]&&p.b==expected[i+2]&&p.a==expected[i+3];
     }UnloadImage(im);
    }
    material.maps[MATERIAL_MAP_ROUGHNESS].texture={};material.maps[MATERIAL_MAP_OCCLUSION].texture={};UnloadMaterial(material);
    TerrainGpu terrain;RenderTexture2D target=LoadRenderTexture(720,480);
    if(!IsRenderTextureValid(target))throw std::runtime_error("PBR test framebuffer unavailable");
    auto frame=[&](bool detail){
     effects.materialDetail=detail;
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);terrain.draw(camera,6,effects);EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("PBR readback unavailable");
     std::vector<unsigned char> data;
     for(int y=192;y<288;++y)for(int x=312;x<408;++x){auto p=GetImageColor(im,x,y);data.insert(data.end(),{p.r,p.g,p.b});}
     UnloadImage(im);return data;
    };
    auto plain=frame(false),detailed=frame(true),repeat=frame(true);
    std::size_t changed=0,lit=0;for(std::size_t i=0;i<plain.size();++i){if(std::abs(int(plain[i])-int(detailed[i]))>3)++changed;if(detailed[i]>20)++lit;}
    TraceLog(LOG_INFO,"PBR terrain: changed=%zu of %zu, lit=%zu, stable=%d",changed,plain.size(),lit,int(detailed==repeat));
    ok=ok&&!shaders.compatibility()&&terrain.gpuActive()&&changed>plain.size()/20&&lit>plain.size()/3&&detailed==repeat;
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("PBR material GPU regression");
   TraceLog(LOG_INFO,"PBR material maps and terrain pixels validated");return 0;
  }
  if(orbitalOcclusionTest){
   bool ok=true;
   {
    Renderer renderer;RenderTexture2D target=LoadRenderTexture(720,480);
    if(!IsRenderTextureValid(target))throw std::runtime_error("Orbital occlusion framebuffer unavailable");
    ua::Camera camera;Vec earth=eclipticToWorld(solarBodyPosition(3,j2000));double radius=solarBodyRadius(3)/(auKm*pcAu);
    camera.position=earth-earth.unit()*(3.5*radius);camera.lookAt(earth);
    const Vec forward=camera.forward();
    Object nebula;nebula.id="M42";nebula.name="Occlusion fixture";nebula.kind=Kind::nebula;nebula.position=camera.position+forward*40.;
    Object rear;rear.id="rear";rear.name="Rear asteroid";rear.kind=Kind::asteroid;rear.radiusKm=solarBodyRadius(3)*.10;rear.position=earth+forward*(2*radius);
    Object front=rear;front.id="front";front.name="Front asteroid";front.position=camera.position+forward*radius;
    const std::vector<Object> scene{nebula,rear,front};
    auto frame=[&](std::vector<std::size_t> ids,bool solar){
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.clearHits();
     renderer.additional(scene,ids,camera,-1,0,720,480,!solar);
     if(solar)renderer.solar(camera,j2000,-1,720,480,true,true,100,false,&scene,&ids);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("Orbital occlusion readback unavailable");
     std::vector<unsigned char> data;for(int y=232;y<248;++y)for(int x=352;x<368;++x){auto p=GetImageColor(im,x,y);data.insert(data.end(),{p.r,p.g,p.b});}
     UnloadImage(im);return data;
    };
    auto sky=frame({0},false),earthOnly=frame({},true),behind=frame({0,1},true);
    auto pick=renderer.pick(360,240);
    auto foreground=frame({0,1,2},true);auto frontPick=renderer.pick(360,240);
    auto energy=[](const auto& pixels){double sum=0;for(auto v:pixels)sum+=v;return sum/pixels.size();};
    auto difference=[](const auto& a,const auto& b){double sum=0;for(std::size_t i=0;i<a.size();++i)sum+=std::abs(int(a[i])-int(b[i]));return sum/a.size();};
    double hiddenDiff=difference(earthOnly,behind),frontDiff=difference(behind,foreground);
    TraceLog(LOG_INFO,"Orbital occlusion: sky=%.2f Earth=%.2f hidden difference=%.3f foreground difference=%.3f",energy(sky),energy(earthOnly),hiddenDiff,frontDiff);
    ok=energy(sky)>5&&energy(earthOnly)>10&&hiddenDiff<2&&frontDiff>5&&pick&&*pick==103&&frontPick&&*frontPick==2;
    // Close-up Earth captures are separate from the occlusion assertions.
    // The pair isolates cloud volume artifacts from the base surface map.
    camera.position=earth-earth.unit()*(1.45*radius);camera.lookAt(earth);
    for(bool clouds:{false,true}){
     renderer.clouds(clouds);renderer.stellarSurface(0.,true,false,1.,2);
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.clearHits();
     renderer.solar(camera,j2000,-1,720,480,true,true,100);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);
     if(im.data){ImageFlipVertical(&im);ExportImage(im,clouds?"native-smoke-earth-close-clouds.png":"native-smoke-earth-close-clear.png");UnloadImage(im);}
    }
    // Camera on the anti-solar side, compare inspection and physical modes.
    camera.position=earth+earth.unit()*(3.0*radius);camera.lookAt(earth);
    renderer.clouds(true);
    for(bool inspection:{false,true}){
     renderer.nightInspection(inspection);
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.clearHits();
     renderer.solar(camera,j2000,-1,720,480,true,true,100);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);
     if(im.data){ImageFlipVertical(&im);ExportImage(im,inspection?"native-smoke-earth-night-inspection.png":"native-smoke-earth-night-physical.png");UnloadImage(im);}
    }
    // Reproduce the reported Solar-system view at half an AU, with solar
    // contrast enabled, no catalog page, and the actual orbital renderer.
    camera.position={.5/pcAu,0,0};camera.lookAt({});
    auto solarFrame=[&](bool glow,const char* name){
     renderer.stellarPhotography(0.,glow,true,-4.,true,false);
     BeginDrawing();BeginTextureMode(target);ClearBackground(Color{3,5,9,255});renderer.clearHits();
     renderer.solar(camera,j2000,-1,720,480,true,true,100);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);
     if(!im.data)throw std::runtime_error("Solar glare readback unavailable");
     ImageFlipVertical(&im);if(!ExportImage(im,name)){UnloadImage(im);throw std::runtime_error("Solar glare capture failed");}
     double total=0.;int count=0;
     for(int y=185;y<220;++y)for(int x=440;x<490;++x){total+=GetImageColor(im,x,y).b;++count;}
     UnloadImage(im);return total/count;
    };
    double glow=solarFrame(true,"native-smoke-solar-glare.png");bool active=renderer.solarGlareActive();
    double plain=solarFrame(false,"native-smoke-solar-glare-off.png");
    TraceLog(LOG_INFO,"Solar contrast glare: active=%d on=%.2f off=%.2f",int(active),glow,plain);
    ok=ok&&active&&!renderer.solarGlareActive()&&glow>plain+8.;
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Orbital occlusion pixel/picking regression");
   TraceLog(LOG_INFO,"Orbital occlusion pixels and picking validated");return 0;
  }
  if(solarApproachTest){
   bool ok=true;
   {
    Renderer renderer;auto target=LoadRenderTexture(720,480);
    if(!IsRenderTextureValid(target))throw std::runtime_error("Solar approach framebuffer unavailable");
    renderer.atmosphere(false);renderer.clouds(false);renderer.stellarSurface(0.,true,false,1.,2);
    const int id=3;const Vec center=eclipticToWorld(solarBodyPosition(id,j2000));const double radius=solarBodyRadius(id)*1000.;
    const std::vector<StellarEmitter> lamps;
    renderer.lighting(false,true,0.,lamps);
    auto capture=[&](double ratio,bool night,bool inspection,bool gpu,bool compatibility){
     ua::Camera camera;camera.position=center+center.unit()*(ratio*radius/metresPerPc*(night?1.:-1.));camera.lookAt(center);
     const bool surface=solarTerrainVisible((camera.position-center).length()*metresPerPc,radius);
     renderer.nightInspection(inspection);
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.clearHits();
     renderer.solar(camera,j2000,-1,720,480,true,true,100,false,nullptr,nullptr,0,-1,surface?id:-1);
     if(surface){
      SurfaceCamera local;local.reset(radius,unsigned(id+99));local.ocean=false;
      enterExoFrame(local,worldToBody(camera.position-center,id,j2000),worldToBody(camera.forward(),id,j2000),worldToBody(camera.up(),id,j2000));
      local.renderForward=worldToBody(camera.forward(),id,j2000).unit();local.renderUp=worldToBody(camera.up(),id,j2000).unit();
      PlanetEffects view;view.profile=id;view.nightInspection=inspection;view.compositeSky=true;view.atmosphere=false;view.clouds=false;view.hdr=false;view.pathTracing=false;view.gpuTerrain=gpu;view.compatibility=compatibility;view.virtualTextures=false;view.materialDetail=false;view.surfaceScatter=false;
      view.actualSun=worldToBody(center*-1.,id,j2000).unit();view.lighting=solarLighting(id,j2000,false,true,lamps);
      renderer.terrain(local,24,view);
      ok=ok&&renderer.terrainMapWidth()>=1024;
      if(gpu)ok=ok&&renderer.terrainGpuActive();
     }else if(ratio<4.)ok=ok&&renderer.orbitalMapWidth()>=1024;
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("Solar approach readback unavailable");
     double sum=0.;for(int y=232;y<248;++y)for(int x=352;x<368;++x){auto p=GetImageColor(im,x,y);sum+=(double(p.r)+p.g+p.b)/3.;}
     UnloadImage(im);
     double value=sum/256.;TraceLog(LOG_INFO,"Solar approach ratio %.3f surface=%d night=%d inspection=%d GPU=%d safe=%d center=%.2f",ratio,int(surface),int(night),int(inspection),int(gpu),int(compatibility),value);
     return value;
    };
    for(double ratio:{2.,1.70,1.05})ok=(capture(ratio,false,true,true,false)>8.)&&ok;
    for(double ratio:{2.,1.70,1.05}){
     double plain=capture(ratio,true,false,false,false),lit=capture(ratio,true,true,false,false);
     ok=ok&&lit>12.&&lit>plain+2.;
    }
    double safeDay=capture(1.70,false,true,true,true),safeNight=capture(1.05,true,true,false,true);
    ok=ok&&safeDay>8.&&safeNight>4.;
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Solar mapped approach regression");
   TraceLog(LOG_INFO,"Solar mapped approach and night visibility validated");return 0;
  }
  if(galaxyRegression){
   bool ok=true;
   {
    Renderer renderer;RenderTexture2D target=LoadRenderTexture(720,480);
    if(!IsRenderTextureValid(target))throw std::runtime_error("Galaxy regression framebuffer unavailable");
    ua::Camera camera;
    auto energy=[](const auto& pixels){double sum=0;for(auto v:pixels)sum+=v;return pixels.empty()?0.:sum/pixels.size();};
    auto difference=[](const auto& a,const auto& b){double sum=0;for(std::size_t i=0;i<a.size();++i)sum+=std::abs(int(a[i])-int(b[i]));return sum/a.size();};
    // Regression: the interactive caller previously passed 0 (no resolved
    // terrain) as resolvedBody, which skipped the Sun's body ID entirely.
    // Reproduce the reported outer Solar-system distance with bloom disabled.
    camera.position=eclipticToWorld({0,21.55,0});camera.lookAt({});
    renderer.stellarPhotography(0.,false,false,-4.,true,false);
    BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.clearHits();
    renderer.solar(camera,j2000,-1,720,480,true,true,100,false,nullptr,nullptr,0,-1,0);
    EndTextureMode();EndDrawing();
    auto sunPick=renderer.pick(360,240);
    Image outerSun=LoadImageFromTexture(target.texture);
    double peak=0.;
    if(outerSun.data){for(int y=238;y<=242;++y)for(int x=358;x<=362;++x){auto p=GetImageColor(outerSun,x,y);peak=std::max(peak,double(p.r)+p.g+p.b);}
     ImageFlipVertical(&outerSun);ExportImage(outerSun,"native-smoke-outer-solar-sun.png");UnloadImage(outerSun);}
    TraceLog(LOG_INFO,"Outer Solar Sun: center peak=%.0f pick=%d",peak,sunPick?int(*sunPick):-1);
    ok=ok&&peak>150.;
    // Verify that the atlas and explorer render the same galaxy at the
    // same physical camera pose at the hand-off distance. Also click an
    // actual sampled star and resolve its original GS index.
    Object fixture;fixture.id="Galaxy seam fixture";fixture.name=fixture.id;fixture.kind=Kind::galaxy;
    fixture.position={1e7,0,0};fixture.distancePc=1e7;fixture.extentPc=9000.;fixture.morphology=-4.;
    std::vector<Object> galaxies{fixture};SpatialIndex galaxyIndex(galaxies);
    DeepGpu explorer;explorer.configure(fixture.id,catalogPath.parent_path(),&fixture);
    const auto galaxyCoordinates=galaxyFrame(fixture,explorer.radiusPc());
    ua::Camera eye;eye.position={.4,2.4,.8};eye.lookAt({});eye.speed=.1;
    auto worldEye=galaxyCoordinates.leave(eye);auto localEye=galaxyCoordinates.enter(worldEye);
    constexpr std::size_t sampleCount=1024;constexpr int steps=48;
    renderer.galaxyPreviewSettings(catalogPath.parent_path(),sampleCount,steps,true,true);
    auto galaxyFramePixels=[&](bool local,const char* name){
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.clearHits();
     if(local)explorer.draw(localEye,explorer.morphology(),deepSeed(fixture.id),sampleCount,steps,true,true,{},true);
     else renderer.catalog(galaxies,galaxyIndex,worldEye,Mode::universe,false,0,-1,720,480,4096);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);std::vector<unsigned char> data;
     if(im.data){ImageFlipVertical(&im);ExportImage(im,name);
      for(int y=60;y<420;y+=3)for(int x=60;x<660;x+=3){auto p=GetImageColor(im,x,y);data.insert(data.end(),{p.r,p.g,p.b});}
      UnloadImage(im);
     }return data;
    };
    auto atlasGalaxy=galaxyFramePixels(false,"native-smoke-galaxy-atlas.png");
    auto localGalaxy=galaxyFramePixels(true,"native-smoke-galaxy-local.png");
    bool seam=!atlasGalaxy.empty()&&atlasGalaxy.size()==localGalaxy.size();
    if(seam)seam=energy(atlasGalaxy)>.2&&difference(atlasGalaxy,localGalaxy)<2.;
    GalaxyPopulation expected;expected.reset(galaxyProfile(fixture),deepSeed(fixture.id));
    bool picked=false;
    for(std::size_t i=0;i<sampleCount&&!picked;++i){
     auto star=expected.star((std::uint64_t(i)*expected.size()+expected.size()/2)/sampleCount);
     auto p=localEye.project(star.position/explorer.radiusPc(),720,480);
     if(!p||p->x<30||p->x>690||p->y<30||p->y>450)continue;
     auto hit=explorer.pick(localEye,p->x,p->y,720,480);
     if(hit){auto n=std::stoull(hit->id.substr(hit->id.rfind('-')+1));auto actual=explorer.address(n);
      picked=actual&&(actual->position-hit->position).length()<1e-8;
     }
    }
    // Hidden star layers must never leave invisible selectable points.
    BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
    explorer.draw(localEye,explorer.morphology(),deepSeed(fixture.id),sampleCount,steps,true,false,{},true);
    EndTextureMode();EndDrawing();
    bool hidden=!explorer.pick(localEye,360,240,720,480);
    TraceLog(LOG_INFO,"Galaxy seam and picking: match=%d pick=%d hidden=%d",int(seam),int(picked),int(hidden));
    ok=ok&&hidden;
    ok=ok&&seam&&picked;
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Galaxy/Sun pixel and selection regression");
   TraceLog(LOG_INFO,"Galaxy and Sun regression validated");return 0;
  }
  if(colorPageTest){
   // Deterministic raw page fixture, no real planetary asset required.
   bool ok=true;
   auto root=std::filesystem::temp_directory_path()/"ua-color-pages-gpu-test";
   std::filesystem::create_directories(root);
   {std::ofstream f(root/"index.txt");f<<"UA-COLOR-1 1 1024 512\n";}
   auto write=[&](std::uint64_t id,unsigned char red,unsigned char green){
    std::vector<unsigned char> data(colorPageBytes);for(std::size_t i=0;i<data.size();i+=4){data[i]=red;data[i+1]=green;data[i+2]=17;data[i+3]=255;}
    std::ofstream out(root/(std::to_string(id)+".rgba"),std::ios::binary);out.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));
   };
   Tile base{0,0,-1,-1,2,1};auto child=tileChildren(base)[0],missing=tileChildren(base)[1];
   write(base.id,211,31);write(child.id,29,203);std::filesystem::remove(root/(std::to_string(missing.id)+".rgba"));
   {
    ColorGpu cache;SurfaceCamera camera;camera.reset(100000,42);
    for(int i=0;i<180&&cache.cached()<1;++i){cache.prepare(root,8,camera,{base});WaitTime(.005);}
    auto parent=cache.lookup(child);ok=ok&&parent.has_value()&&cache.cached()==1&&cache.bytes()<=8*1048576;
    for(int i=0;i<180&&cache.cached()<2;++i){cache.prepare(root,8,camera,{child,missing});WaitTime(.005);}
    auto a=cache.lookup(child),b=cache.lookup(missing);
    ok=ok&&a.has_value()&&b.has_value()&&parent.has_value()&&(*a)[2]>(*parent)[2]&&std::abs((*b)[2]-(*parent)[2])<1e-8;
    if(a&&b&&cache.texture().id){
      ok=ok&&!cache.lookup(child,7.);
     Image im=LoadImageFromTexture(cache.texture());if(!im.data)ok=false;
     else{auto pixel=[&](auto uv){return GetImageColor(im,int((uv[0]+uv[2]*.5)*im.width),int((uv[1]+uv[3]*.5)*im.height));};
      Color c=pixel(*a),p=pixel(*b);ok=ok&&c.g==203&&c.r==29&&p.r==211&&p.g==31;UnloadImage(im);}
    }else ok=false;
    cache.prepare({},8,camera,{base});ok=ok&&!cache.texture().id&&!cache.lookup(child);
    ExoSurface model;model.seed=17;model.biome=ExoBiome::airless;Tile deep=base;
    for(int k=0;k<9;++k)deep=tileChildren(deep)[0];
    for(int i=0;i<2000&&cache.cached()<15;++i){cache.prepareModel(model,2,8,camera.position/camera.radiusM,{deep});WaitTime(.005);}
    auto high=cache.lookup(deep);
    ok=ok&&cache.depth()==9&&cache.cached()>=15&&cache.bytes()<=8*1048576&&high&&std::abs((*high)[2]*cache.texture().width-128.)<.01;
    if(high){Image im=LoadImageFromTexture(cache.texture());if(!im.data)ok=false;else{
      auto generated=exoColorPage(model,deep);int x=int((*high)[0]*im.width+.5f),y=int((*high)[1]*im.height+.5f);
      Color pixel=GetImageColor(im,x+64,y+64);std::size_t i=(65*colorSide+65)*4;
      ok=ok&&pixel.r==generated[i]&&pixel.g==generated[i+1]&&pixel.b==generated[i+2];
      auto response=exoMaterialPage(model,deep);Color material=GetImageColor(im,x+64,y+64+im.height/2);
      ok=ok&&material.r==response[i]&&material.g==response[i+1]&&material.b==response[i+2]&&material.a==response[i+3];UnloadImage(im);
      auto table=cache.pageTable();ok=ok&&table.id&&table.width==int(sparseColorWidth)&&table.height==int(sparseColorHeight);
    }}
    TraceLog(LOG_INFO,"Procedural 64K face pages: %zu / depth %d",cache.cached(),cache.depth());
   }
   std::filesystem::remove_all(root);ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Virtual surface color regression");
   TraceLog(LOG_INFO,"Virtual surface color cache pixels validated");return 0;
  }
  if(terrainGpuTest){
   // Compare matching measured-height fixture against CPU rendering on a real GL device.
   bool ok=true;
   {
    TerrainGpu gpu,cpu;
    RenderTexture2D target=LoadRenderTexture(720,480);
    if(!IsRenderTextureValid(target))throw std::runtime_error("Terrain test framebuffer unavailable");
    SurfaceCamera camera;camera.reset(100000,42);camera.dem=std::make_shared<const ElevationGrid>(4,2,std::vector<std::int16_t>(8,200));
    camera.position={110200,0,0};camera.pitch=-pi/2+.03;
    PlanetEffects effects;effects.profile=0;effects.atmosphere=false;effects.clouds=false;effects.materialDetail=false;effects.hdr=false;effects.actualSun={1,0,0};
    auto frame=[&](TerrainGpu& renderer,bool gpuMode,bool compatibility,std::size_t budget,bool read){
     effects.gpuTerrain=gpuMode;effects.compatibility=compatibility;
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);renderer.draw(camera,budget,effects);EndTextureMode();EndDrawing();
     if(!read)return 0;
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("Terrain readback unavailable");
     int total=0;for(int y=232;y<248;++y)for(int x=352;x<368;++x){auto p=GetImageColor(im,x,y);total+=int(p.r)+p.g+p.b;}
     UnloadImage(im);return total/256;
    };
    for(bool compatibility:{true,false}){
     int a=frame(gpu,true,compatibility,6,true),b=frame(cpu,false,compatibility,6,true);
     TraceLog(LOG_INFO,"Terrain GPU/CPU center: compatibility=%d gpu=%d cpu=%d",int(compatibility),a,b);
     ok=ok&&gpu.gpuActive()&&!cpu.gpuActive()&&a>60&&b>60&&std::abs(a-b)<45;
    }
    for(int i=0;i<120&&gpu.active()<=6;++i)frame(gpu,true,true,24,false);
    ok=ok&&gpu.gpuActive()&&gpu.active()>6&&gpu.active()<=24&&gpu.cached()>=gpu.active()&&gpu.cached()<=400;
    TraceLog(LOG_INFO,"Terrain GPU frontier: %zu active / %zu cached",gpu.active(),gpu.cached());
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Terrain GPU displacement regression");
   TraceLog(LOG_INFO,"Terrain GPU displacement pixels and LOD validated");return 0;
  }
  if(starAnimationTest){
   // Offscreen RGBA8 framebuffer readback, independent of front/back window swaps.
   bool ok=true;
   for(bool safe:{false,true}){
    StarGpu::forceCompatibility(safe);
    StarGpu probe;RenderTexture2D target=LoadRenderTexture(720,480);
    if(!IsRenderTextureValid(target))throw std::runtime_error("Stellar animation test framebuffer unavailable");
    Object star;star.id="animation-test";star.kind=Kind::star;star.colorIndex=.65;star.luminositySolar=1;star.absoluteMagnitude=4.83;
    double radius=estimatedRadiusPc(star);star.position={0,0,3*radius};
    std::vector<Object> fixture{star};ua::Camera camera;camera.lookAt({0,0,1});
    auto frame=[&](double phase,bool detail,const char* preview=nullptr,bool corona=true){
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
     probe.surfaceEffects(phase,detail,corona,1);
     probe.draw(fixture,{0},camera,720,480,false,false,true,0);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("Stellar test readback failed");
     if(preview){
      ImageFlipVertical(&im);
      if(!ExportImage(im,preview)){UnloadImage(im);throw std::runtime_error("Stellar preview export failed");}
      ImageFlipVertical(&im);
     }
     std::vector<unsigned char> data;data.reserve(201*201*3);
     for(int y=140;y<=340;++y)for(int x=260;x<=460;++x){auto p=GetImageColor(im,x,y);data.push_back(p.r);data.push_back(p.g);data.push_back(p.b);}
     UnloadImage(im);return data;
    };
    auto first=frame(0,true,safe?"native-smoke-star-compatible.png":"native-smoke-star-glsl.png");
    auto geometryBuilds=probe.fallbackGeometryBuilds();
    auto repeat=frame(0,true);
    auto next=frame(2.4,true,safe?"native-smoke-star-compatible-later.png":"native-smoke-star-glsl-later.png");
    auto normal=frame(0,false);
    std::size_t changed=0,modeChanged=0,lit=0;for(std::size_t i=0;i<first.size();++i){if(std::abs(int(first[i])-int(next[i]))>4)++changed;if(std::abs(int(first[i])-int(normal[i]))>4)++modeChanged;if(first[i]>40)++lit;}
    ok=ok&&(probe.usingFallback()==safe)&&first==repeat&&changed>first.size()/20&&modeChanged>first.size()/20&&lit>first.size()/2;
    if(safe)ok=ok&&geometryBuilds==1&&probe.fallbackGeometryBuilds()==geometryBuilds;
    TraceLog(LOG_INFO,"Photosphere geometry builds: %zu",probe.fallbackGeometryBuilds());
    TraceLog(LOG_INFO,"Stellar animation: safe=%d frozen=%d changed=%zu mode=%zu lit=%zu",int(safe),int(first==repeat),changed,modeChanged,lit);
    auto coronaFrame=[&](bool enabled,double phase=0.){
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
     probe.surfaceEffects(phase,true,enabled,1);probe.draw(fixture,{0},camera,720,480,false,false,true,0);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);if(!im.data)throw std::runtime_error("Corona readback unavailable");
     std::vector<Color> result;result.reserve(720*480);
     for(int y=0;y<480;++y)for(int x=0;x<720;++x)result.push_back(GetImageColor(im,x,y));
     UnloadImage(im);return result;
    };
    auto on=coronaFrame(true),off=coronaFrame(false);
    std::size_t limbChanged=0,diskChanged=0;
    for(int y=0;y<480;++y)for(int x=0;x<720;++x){auto a=on[y*720+x],b=off[y*720+x];
     int diff=std::abs(int(a.r)-int(b.r))+std::abs(int(a.g)-int(b.g))+std::abs(int(a.b)-int(b.b));
     double r=std::hypot(x-360.,y-240.);
     if(diff>6&&r>150)++limbChanged;if(diff>6&&r<100)++diskChanged;
    }
    TraceLog(LOG_INFO,"Corona toggle: safe=%d limb changed=%zu disk changed=%zu",int(safe),limbChanged,diskChanged);
    ok=ok&&limbChanged>15&&diskChanged==0;
    auto coronaLater=coronaFrame(true,2.4),coronaFrozen=coronaFrame(true);
    std::size_t flowChanged=0,frozenChanged=0;
    for(int y=0;y<480;++y)for(int x=0;x<720;++x){
     if(std::hypot(x-360.,y-240.)<150.)continue;
     auto a=on[y*720+x],c=coronaLater[y*720+x],d=coronaFrozen[y*720+x];
     if(std::abs(int(a.r)-int(c.r))+std::abs(int(a.g)-int(c.g))+std::abs(int(a.b)-int(c.b))>2)++flowChanged;
     if(a.r!=d.r||a.g!=d.g||a.b!=d.b)++frozenChanged;
    }
    TraceLog(LOG_INFO,"Corona motion: safe=%d changed=%zu frozen differences=%zu",int(safe),flowChanged,frozenChanged);
    ok=ok&&flowChanged>15&&frozenChanged==0;
    if(!safe){
     camera.position=star.position+Vec{0,0,1.4*radius};
     camera.lookAt(camera.position+Vec{0,0,radius});
     auto insideOn=coronaFrame(true),insideOff=coronaFrame(false);
     std::size_t outwardChanged=0;
     for(std::size_t i=0;i<insideOn.size();++i){
      auto a=insideOn[i],b=insideOff[i];
      if(std::abs(int(a.r)-int(b.r))+std::abs(int(a.g)-int(b.g))+std::abs(int(a.b)-int(b.b))>2)++outwardChanged;
     }
     TraceLog(LOG_INFO,"Inside corona facing outward: changed=%zu",outwardChanged);
     ok=ok&&outwardChanged>15;
    }
    // Regression for a hot blue star resembling the reported HIP 26405 view.
    // Approximate fixture only; no observed photospheric image is implied.
    {
     StarGpu hotProbe;Object hot;hot.id="hot-star-photographic-regression";hot.kind=Kind::star;
     hot.colorIndex=-.29;hot.luminositySolar=328.;hot.absoluteMagnitude=-1.46;
     double hotRadius=estimatedRadiusPc(hot);hot.position={0,0,3*hotRadius};
     std::vector<Object> scene{hot};ua::Camera hotCamera;hotCamera.lookAt({0,0,1});
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
     hotProbe.surfaceEffects(2.4,true,true,1.);
     hotProbe.draw(scene,{0},hotCamera,720,480,false,false,true,-.4);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);
     if(!im.data)throw std::runtime_error("Hot star regression readback unavailable");
     ImageFlipVertical(&im);
     if(!ExportImage(im,safe?"native-smoke-hot-star-compatible.png":"native-smoke-hot-star-glsl.png")){
      UnloadImage(im);throw std::runtime_error("Hot star preview export failed");
     }
     double disk=0.,halo=0.;std::size_t nd=0,nh=0;
     int minBlue=255,maxBlue=0;
     for(int y=60;y<420;++y)for(int x=170;x<550;++x){
      auto col=GetImageColor(im,x,y);double rad=std::hypot(x-360.,y-240.);
      double l=.2126*col.r+.7152*col.g+.0722*col.b;
      if(rad<65.){disk+=l;++nd;minBlue=std::min(minBlue,int(col.b));maxBlue=std::max(maxBlue,int(col.b));}
      if(rad>155.&&rad<190.){halo+=l;++nh;}
     }
     UnloadImage(im);disk/=std::max<std::size_t>(nd,1);halo/=std::max<std::size_t>(nh,1);
     TraceLog(LOG_INFO,"Hot star photographic regression: safe=%d disk=%.2f halo=%.2f blue span=%d",int(safe),disk,halo,maxBlue-minBlue);
     ok=ok&&disk>110.&&halo>0.1&&halo<disk*.65&&maxBlue-minBlue<130;
    }
    // Wide photographic glare regression, independent of coronal animation.
    if(!safe){
     StarGpu glowProbe;Object source;source.id="bright-optics-regression";source.kind=Kind::star;
     source.position={0,0,10};source.absoluteMagnitude=-2.;source.colorIndex=.05;
     std::vector<Object> scene{source};ua::Camera view;view.lookAt(source.position);
     auto glareFrame=[&](bool enabled,const char* name){
      BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
      glowProbe.draw(scene,{0},view,720,480,false,false,enabled,0);
      EndTextureMode();EndDrawing();
      Image im=LoadImageFromTexture(target.texture);
      if(!im.data)throw std::runtime_error("Glare readback unavailable");
      ImageFlipVertical(&im);
      if(name&&!ExportImage(im,name)){UnloadImage(im);throw std::runtime_error("Glare capture failed");}
      std::vector<Color> colors;colors.reserve(720*480);
      for(int y=0;y<480;++y)for(int x=0;x<720;++x)colors.push_back(GetImageColor(im,x,y));
      UnloadImage(im);return colors;
     };
     auto enabled=glareFrame(true,"native-smoke-photographic-glare.png");bool active=glowProbe.glareActive();
     auto disabled=glareFrame(false,"native-smoke-photographic-glare-off.png");
     double horizontal=0.,vertical=0.,background=0.;int count=0;
     for(int k=45;k<=70;++k)for(int j=-1;j<=1;++j){
      horizontal+=enabled[(240+j)*720+360+k].b;
      vertical+=enabled[(240+k)*720+360+j].b;
      background+=disabled[(240+j)*720+360+k].b;++count;
     }
     horizontal/=count;vertical/=count;background/=count;
     TraceLog(LOG_INFO,"Photographic glare: active=%d horizontal=%.2f vertical=%.2f disabled=%.2f",int(active),horizontal,vertical,background);
     ok=ok&&active&&!glowProbe.glareActive()&&horizontal>background+5.&&horizontal>vertical+1.&&background<3.;
     // Isolate the exact high-flux unresolved Sun case reported at 4.322 AU.
     // Compare full vs glare-only at the old square sprite corners.
     StarGpu sunProbe;Object sun;sun.id="Sun";sun.kind=Kind::star;sun.absoluteMagnitude=4.83;sun.luminositySolar=1.;
     const std::vector<Object> solarScene{sun};
     auto solarGlareFrame=[&](double au,bool only,const char* name){
      ua::Camera solarView;solarView.position={0,0,-au/pcAu};solarView.lookAt({});
      BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
      sunProbe.draw(solarScene,{0},solarView,720,480,false,false,true,0.,only);
      EndTextureMode();EndDrawing();
      Image im=LoadImageFromTexture(target.texture);
      if(!im.data)throw std::runtime_error("Solar PSF readback unavailable");
      ImageFlipVertical(&im);
      if(name&&!ExportImage(im,name)){UnloadImage(im);throw std::runtime_error("Solar PSF capture failed");}
      std::vector<Color> colors;colors.reserve(720*480);
      for(int y=0;y<480;++y)for(int x=0;x<720;++x)colors.push_back(GetImageColor(im,x,y));
      UnloadImage(im);return colors;
     };
     auto full=solarGlareFrame(4.322,false,"native-smoke-solar-4au.png");
     auto optics=solarGlareFrame(4.322,true,nullptr);
     auto distant=solarGlareFrame(30.,false,"native-smoke-solar-30au.png");
     double nearEnergy=0.,farEnergy=0.;
     int cornerError=0;
     for(int y=-13;y<=13;++y)for(int x=-13;x<=13;++x){
      if(x*x+y*y<225)continue;
      auto i=(240+y)*720+360+x;
      cornerError=std::max(cornerError,std::abs(int(full[i].b)-int(optics[i].b)));
     }
     for(int y=-30;y<=30;++y)for(int x=65;x<=100;++x){
      auto i=(240+y)*720+360+x;nearEnergy+=full[i].b;farEnergy+=distant[i].b;
     }
     TraceLog(LOG_INFO,"Solar PSF: square corner error=%d near wing=%.2f far wing=%.2f",cornerError,nearEnergy,farEnergy);
     ok=ok&&cornerError<=2&&nearEnergy>farEnergy*1.15;
    }
    // Close-up preview and actual compatibility-cache size regression.
    {
     StarGpu closeProbe;closeProbe.plasmaQuality(2);
     Object giant;giant.id="closeup-giant-resolution";giant.kind=Kind::star;giant.colorIndex=1.1;giant.luminositySolar=371.;
     double r=estimatedRadiusPc(giant);giant.position={0,0,1.65*r};
     std::vector<Object> scene{giant};ua::Camera view;view.lookAt({0,0,1});
     BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
     closeProbe.surfaceEffects(1.0,true,true,1.);
     closeProbe.draw(scene,{0},view,720,480,false,false,true,-.4);
     EndTextureMode();EndDrawing();
     Image im=LoadImageFromTexture(target.texture);
     if(!im.data)throw std::runtime_error("Closeup star readback failed");
     ImageFlipVertical(&im);
     bool exported=ExportImage(im,safe?"native-smoke-closeup-compatible.png":"native-smoke-closeup-glsl.png");
     UnloadImage(im);
     TraceLog(LOG_INFO,"Closeup renderer: safe=%d cache=%d observation=%d",int(safe),closeProbe.fallbackResolution(),closeProbe.observationResolution());
     ok=ok&&exported&&(safe?closeProbe.fallbackResolution()>=640:!closeProbe.usingFallback());
     if(!safe){
      // A surface flyby at 1.002 stellar radii is far beyond the old
      // screen-radius-based LOD. Capture the zoomed-in field for review.
      view.position=giant.position-Vec{0,0,r*1.002};view.lookAt(giant.position);
      BeginDrawing();BeginTextureMode(target);ClearBackground(BLACK);
      closeProbe.surfaceEffects(1.0,true,false,1.);
      closeProbe.draw(scene,{0},view,720,480,false,false,false,-.7);
      EndTextureMode();EndDrawing();
      Image zoom=LoadImageFromTexture(target.texture);
      if(!zoom.data)throw std::runtime_error("Extreme closeup readback failed");
      ImageFlipVertical(&zoom);
      bool saved=ExportImage(zoom,"native-smoke-ultra-closeup-glsl.png");
      double mean=0.,variation=0.;std::size_t n=0;
      for(int y=120;y<360;++y)for(int x=240;x<480;++x){
       auto a=GetImageColor(zoom,x,y),b=GetImageColor(zoom,x+1,y);
       mean+=a.r;variation+=std::abs(int(a.r)-int(b.r));++n;
      }
      UnloadImage(zoom);
      TraceLog(LOG_INFO,"Extreme photosphere closeup: mean=%.3f pixel variation=%.3f",mean/n,variation/n);
      ok=ok&&saved&&mean/n>40.&&variation/n>.05;
     }
    }
    UnloadRenderTexture(target);
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Stellar animation pixel regression");
   TraceLog(LOG_INFO,"Stellar animation pixels validated");return 0;
  }
  if(starOcclusionTest){
   // Same pixels before/after adding one foreground and one background star.
   bool ok=true;
   for(bool safe:{false,true})for(bool hdrMode:{false,true}){
    StarGpu::forceCompatibility(safe);
    {StarGpu probe;PlanetHdr hdr;std::vector<Object> a(3);for(auto& o:a){o.kind=Kind::star;o.colorIndex=.65;o.absoluteMagnitude=4;}
     ua::Camera testCam;testCam.position={};testCam.lookAt({0,0,1});
     a[0].luminositySolar=1;double r=estimatedRadiusPc(a[0]),focal=GetScreenHeight()/(2*std::tan(pi/6));
     a[0].position={0,0,4*r};a[1].position=Vec{0,0,1}+testCam.right()*(34/focal);
     a[2].position=Vec{0,0,2*r}+testCam.right()*(-34*2*r/focal);
     a[1].absoluteMagnitude=0;a[2].absoluteMagnitude=0;
     auto frame=[&](const std::vector<std::size_t>& ids){
      BeginDrawing();ClearBackground(BLACK);bool active=hdrMode&&hdr.begin(GetScreenWidth(),GetScreenHeight());
      probe.draw(a,ids,testCam,GetScreenWidth(),GetScreenHeight(),false,active,true,-.5);
      if(active)hdr.end(-.5,false);rlDrawRenderBatchActive();
      if(hdrMode&&!active)ok=false;
      Image im=LoadImageFromScreen();EndDrawing();std::array<int,2> result{};if(!im.data){ok=false;return result;}
      for(int k=0;k<2;++k){auto c=GetImageColor(im,im.width/2+(k==0?34:-34),im.height/2);result[k]=int(c.r)+c.g+c.b;}UnloadImage(im);return result;
     };
     auto before=frame({0}),after=frame({0,1,2});
     TraceLog(LOG_INFO,"Stellar occlusion: safe=%d hdr=%d behind=%d->%d front=%d->%d",int(safe),int(hdrMode),before[0],after[0],before[1],after[1]);
     ok=ok&&(probe.usingFallback()==safe)&&before[0]>80&&std::abs(after[0]-before[0])<=6&&after[1]>before[1]+20;
    }
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Stellar occlusion pixel regression");
   TraceLog(LOG_INFO,"Stellar occlusion pixels validated");return 0;
  }
  if(starFallbackTest){
   bool ok=false;
   {StarGpu probe;std::vector<Object> stars(1);stars[0].kind=Kind::star;stars[0].position={0,0,10};stars[0].absoluteMagnitude=4;stars[0].colorIndex=.65;
    ua::Camera testCam;testCam.lookAt({0,0,1});
    BeginDrawing();ClearBackground(BLACK);probe.draw(stars,{0},testCam,GetScreenWidth(),GetScreenHeight());rlDrawRenderBatchActive();
    Image im=LoadImageFromScreen();EndDrawing();if(im.data){Color pixel=GetImageColor(im,im.width/2,im.height/2);ok=probe.usingFallback()&&int(pixel.r)+pixel.g+pixel.b>100;UnloadImage(im);}
   }
   ua::unloadUiFont();CloseWindow();if(!ok)throw std::runtime_error("Stellar compatibility pixel regression");
   TraceLog(LOG_INFO,"Stellar compatibility pixels validated");return 0;
  }
  {
   ScienceInstaller science(std::filesystem::path(GetApplicationDirectory()).lexically_normal(),!smoke&&!inputTest&&!safeLaunch);
   bool sciencePanel=science.prompt();
   double stellarClock=0;
   Renderer renderer;StarGpu opticsProbe;PlanetHdr opticsHdr;PathGpu pathRenderer;PlanetHdr planetHdr;DeepGpu deepRenderer;BlackHoleGpu blackRenderer;BlackHoleView blackView;bool black=false;ua::Camera cam,deepCamera;bool deep=false,deepDust=true,deepStars=true;bool evolution=false,evolutionPlaying=false,evolutionMagnetic=false;double evolutionMass=12.,evolutionAge=.0,evolutionTime=0.,evolutionZoom=1.;DeepKind deepKind=DeepKind::spiral;std::uint32_t modelSeed=42;std::size_t modelCount=32768;int raySteps=48;std::string modelLabel;Flight flight,deepFlight;std::optional<Object> deepTarget;std::optional<GalaxyFrame> deepFrame;std::string deepGalaxyId;std::optional<GalaxyAddress> pendingGalaxyAddress;std::vector<Object> deepSystem;std::vector<std::size_t> deepSystemIds;ua::Camera deepSystemCam;Flight deepSystemFlight;int deepBody=0;double deepSystemLimit=0;int deepPlanetId=-1,deepRadial=0,deepPendingLand=-1;std::optional<ExoSurface> deepPlanetModel;ua::Camera deepPlanetCam;SurfaceCamera deepPlanetView;bool terrain=false,searching=false,hud=true,physical=false,gaia=false;
   int selected=-1,filter=0,frames=0,lastTemporalFrame=-2;ClickDrag sceneDrag;InspectorState inspector;std::string inspectorHost;int inspectorPrimary=-1;bool orbitZoom=false;int navExo=-1,pendingExo=-1,radialTarget=-1,radialFlight=0;ua::Camera localExo;Vec pendingOffset{};bool pendingInspect=false,localFlightActive=false;std::string activeHost;std::size_t budget=32768;std::string search,notice;
   // Solar-system picking IDs are disjoint from the bounded, replaceable
   // catalog tail. Never infer them from the current resident object count.
   constexpr int offset=10000000;
   const std::size_t staticCount=objects.size();
   GalaxyGateway galaxyGateway;galaxyGateway.reset(objects,staticCount);
   if(staticCount+sectorResidentLimit*sectorStarLimit*64>=std::size_t(offset))throw std::runtime_error("Catalog ID range exhausted");
   std::optional<SectorStream> sectors;if(!observedOnly&&!safeLaunch)sectors.emplace(objects,proceduralSeed,false);
   std::optional<SpatialIndex> streamedIndex;
   ProceduralCounts streamedCounts;
   std::vector<std::string> streamedHosts;
   double lastSectorUpdate=-1.;
   struct SectorSnapshot {ProceduralPopulation population;GalacticLod lod;std::size_t resident{};std::uint64_t revision{};};
   std::uint64_t workerRevision=0,publishedRevision=0;
   std::future<SectorSnapshot> sectorJob;
   std::size_t residentSectors=0;
   GalacticLod galaxyDetail;
   Vec lastSectorRequest{};std::optional<Vec> lastSectorPin;
   bool requestedSectors=false,lastSectorEnabled=false;int lastSectorQuality=-1;
   double jd=std::clamp(2440587.5+std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count()/86400,minJD,maxJD),rate=0;
   PlanetEffects effects;SurfaceCamera surface;surface.reset(6371000,42);std::size_t patchBudget=96;ua::Camera savedCamera;int savedSelected=-1;std::string surfaceName="Synthetic world";int linkedBody=0;bool autoLinked=false;int planetViewId=-1;SurfaceCamera planetView;std::shared_ptr<const ElevationGrid> planetViewDem;ExoTransitionTarget transitionTarget;std::shared_ptr<const ElevationGrid> marsDem,lunarDem;bool triedMarsDem=false,triedLunarDem=false;
   int quality=(smoke||inputTest)?1:2;bool autoQuality=false;QualityController adaptive;Preferences prefs;prefs.proceduralUniverse=!observedOnly;SettingsMenu settingsMenu;bool menuOpen=false;
   auto go=[&](Vec p,double d,bool instant){pendingGalaxyAddress.reset();radialFlight=0;radialTarget=-1;orbitZoom=false;localFlightActive=false;navExo=pendingExo=-1;activeHost.clear();cam.roll=0;terrain=false;linkedBody=0;autoLinked=false;deep=false;black=false;renderer.clearHits();Vec dest=p+Vec{.45,.6,1}*d;if(instant){flight.cancel();cam.position=dest;cam.lookAt(p);cam.speed=d*.25;}else flight.start(cam,dest,p,d*.25);};
   auto preset=[&](int p,bool instant=false){selected=-1;filter=0;go({},presetDistance(p),instant);};
   auto target=[&](bool inspect=false){radialFlight=0;radialTarget=-1;if(selected<0)return;if(selected>=offset){int i=selected-offset;Vec p=eclipticToWorld(solarBodyPosition(i,jd));go(p,i==0?(inspect?bodyFocusDistance(solarRadiusKm):stellarFocusDistance(solarRadiusKm/(auKm*pcAu))):bodyFocusDistance(solarBodyRadius(i)),false);}else{const auto& o=objects.at(std::size_t(selected));if(o.id=="Sun"){selected=offset;go({},inspect?bodyFocusDistance(solarRadiusKm):stellarFocusDistance(solarRadiusKm/(auKm*pcAu)),false);return;}if((o.kind==Kind::exoplanet||o.localBody)&&o.orbitAu>0){
     auto system=exoplanetSystems.find(o.hostName);Object model=o;
     if(system!=exoplanetSystems.end())model.position=objects[system->second.front()].position;
     if(inspect||o.localBody){rate=0;double distance=4*(o.kind==Kind::exoplanet?exoplanetSurface(o).radiusM/metresPerPc:std::max(1.,o.radiusKm)/(auKm*pcAu));if(navExo>=0&&objects[std::size_t(navExo)].hostName==model.hostName){
       auto old=objects[std::size_t(navExo)];old.position=model.position;
       localExo.position=localExo.position+exoplanetOffsetAt(old,jd)-exoplanetOffsetAt(model,jd);
       navExo=selected;pendingExo=-1;localFlightActive=true;activeHost=model.hostName;
       flight.start(localExo,Vec{.45,.6,1}*distance,{},distance*.25);
      }else{go(exoplanetPosition(model,jd),distance,false);pendingExo=selected;pendingOffset=Vec{.45,.6,1}*distance;pendingInspect=true;}}
     else {double distance=std::max(1e-8,3*o.orbitAu/pcAu);go(model.position,distance,false);pendingExo=selected;pendingOffset=Vec{.45,.6,1}*distance;pendingInspect=false;}
     return;
    }if(o.kind==Kind::star){
     auto sys=exoplanetSystems.find(o.id);if(sys==exoplanetSystems.end())sys=exoplanetSystems.find(o.name);
     if(sys!=exoplanetSystems.end()&&!sys->second.empty()){
      int anchor=int(sys->second.front());double rad=estimatedRadiusPc(o),distance=inspect?4*rad:std::max(stellarFocusDistance(rad),systemRadiusPc(objects,sys->second)/4.);
      go(objects[std::size_t(anchor)].position,distance,false);pendingExo=anchor;pendingOffset=Vec{.45,.6,1}*distance;pendingInspect=false;return;
     }
    }double radius=o.kind==Kind::star?estimatedRadiusPc(o):0.;double d=isMinor(o.kind)?std::max(1e-10,4*o.radiusKm/auKm/pcAu):o.kind==Kind::galaxy?1.8*galaxyProfile(o).radiusPc:extendedObject(o.kind)?3*illustrationRadiusPc(o):o.kind==Kind::exoplanet?.0001:2.;Vec destination=isMinor(o.kind)?minorPosition(minor.at(std::size_t(selected)-minorStart),jd):o.position;go(destination,radius>0?(inspect?4*radius:stellarFocusDistance(radius)):d,false);}};
   auto bodyCenter=[&](int id){return eclipticToWorld(solarBodyPosition(id,jd));};
   auto exoOrbit=[&](int index){Object p=objects.at(std::size_t(index));auto sys=exoplanetSystems.find(p.hostName);if(sys!=exoplanetSystems.end())p.position=objects[sys->second.front()].position;return p;};
   auto exoCenter=[&](int index,double epoch){return exoplanetPosition(exoOrbit(index),epoch);};
   auto syncExo=[&]{if(navExo>=0){auto orbit=exoOrbit(navExo);cam=exoAtlasCamera(localExo,orbit.position,exoplanetOffsetAt(orbit,jd));}};
   // Selection remains independent of the authoritative local frame.
   auto selectedPivot=[&]()->std::optional<std::pair<Vec,double>>{
    if(selected<0)return {};
    if(selected>=offset){if(navExo>=0)return {};int id=selected-offset;return std::pair{bodyCenter(id),solarBodyRadius(id)*1000/metresPerPc};}
    const auto& o=objects[std::size_t(selected)];
    if(navExo>=0){auto anchor=exoOrbit(navExo);Vec shift=exoplanetOffsetAt(anchor,jd);
     if((o.kind==Kind::exoplanet||o.localBody)&&o.hostName==anchor.hostName&&o.orbitAu>0)
      return std::pair{exoplanetOffsetAt(exoOrbit(selected),jd)-shift,o.kind==Kind::exoplanet?exoplanetSurface(o).radiusM/metresPerPc:std::max(1.,o.radiusKm)/(auKm*pcAu)};
     if(o.kind==Kind::star&&(o.id==anchor.hostName||o.name==anchor.hostName))return std::pair{shift*-1.,estimatedRadiusPc(o)};
     return std::pair{o.position-anchor.position-shift,0.};
    }
    Vec center=o.kind==Kind::exoplanet&&o.orbitAu>0?exoCenter(selected,jd):o.position;
    double radius=o.kind==Kind::exoplanet?exoplanetSurface(o).radiusM/metresPerPc:o.kind==Kind::star?estimatedRadiusPc(o):extendedObject(o.kind)?illustrationRadiusPc(o):o.radiusKm*1000/metresPerPc;
    if(isMinor(o.kind)&&std::size_t(selected)>=minorStart&&std::size_t(selected)-minorStart<minorBounds.size())radius*=minorBounds[std::size_t(selected)-minorStart];
    return std::pair{center,radius};
   };
   auto focus=[&]{
    if(terrain){surface.roll=0;surface.pitch=0;return;}
    if(black||(deep&&evolution))return;
    if(deep){
     if(!deepSystem.empty()){
      if(deepPlanetId>=0){focusCamera(deepPlanetCam,{});deepRadial=0;}
      else if(deepBody>=0&&std::size_t(deepBody)<deepSystem.size()){
       Vec center=deepBody==0?Vec{}:exoplanetOffsetAt(deepSystem[std::size_t(deepBody)],jd);
       deepSystemFlight.cancel();focusCamera(deepSystemCam,center);
      }
     }else if(deepTarget){deepFlight.cancel();focusCamera(deepCamera,deepTarget->position/deepRenderer.radiusPc());}
     else notice="Select a galaxy star first";
     return;
    }
    if(auto pivot=selectedPivot()){flight.cancel();pendingExo=-1;localFlightActive=false;radialFlight=0;radialTarget=-1;auto& c=navExo>=0?localExo:cam;focusCamera(c,pivot->first);syncExo();orbitZoom=true;}
    else notice="Select an object first";
   };
   auto preparePlanetView=[&](int index,const ExoSurface& model){
    if(planetViewId!=index){planetViewId=index;planetViewDem=exoElevation(model);planetView.reset(model.radiusM,model.seed);planetView.dem=planetViewDem;}
    planetView.ocean=prefs.ocean&&model.ocean();
   };
   // A render view derived from the same authoritative local camera used in space.
   // It never owns position or input state.
   auto localPlanetView=[&](int index){
    auto orbit=exoOrbit(index);auto model=exoplanetSurface(orbit);preparePlanetView(index,model);
    planetView.renderForward.reset();planetView.renderUp.reset();
    enterExoFrame(planetView,exoBodyVector(orbit,jd,localExo.position),exoBodyVector(orbit,jd,localExo.forward()),exoBodyVector(orbit,jd,localExo.up()));
    planetView.renderForward=exoBodyVector(orbit,jd,localExo.forward()).unit();planetView.renderUp=exoBodyVector(orbit,jd,localExo.up()).unit();
    return model;
   };
   SurfaceCamera solarView;int solarViewId=-1;
   auto nearestSolar=[&]{int id=0;double best=resolvedPlanetRatio;for(int j=1;j<=lastSolarBody;++j)if(isLandable(j)){double q=(cam.position-bodyCenter(j)).length()*metresPerPc/(solarBodyRadius(j)*1000.);if(q<best){best=q;id=j;}}return id;};
   auto prepareSolarView=[&](int id){
    if(solarViewId!=id){solarViewId=id;solarView.reset(solarBodyRadius(id)*1000,unsigned(id+99));solarView.dem.reset();
     if(id==4){if(!triedMarsDem){triedMarsDem=true;marsDem=ElevationGrid::loadMola(std::filesystem::path(GetApplicationDirectory())/"data"/"elevation"/"mars-mola.img");}solarView.dem=marsDem;}
     if(id==moonId){if(!triedLunarDem){triedLunarDem=true;lunarDem=ElevationGrid::loadLola(std::filesystem::path(GetApplicationDirectory())/"data"/"elevation"/"moon-lola.img");}solarView.dem=lunarDem;}
    }
    solarView.renderForward.reset();solarView.renderUp.reset();
    enterExoFrame(solarView,worldToBody(cam.position-bodyCenter(id),id,jd),worldToBody(cam.forward(),id,jd),worldToBody(cam.up(),id,jd));
    solarView.renderForward=worldToBody(cam.forward(),id,jd).unit();solarView.renderUp=worldToBody(cam.up(),id,jd).unit();
   };
   auto ascend=[&]{
    if(navExo>=0&&objects[std::size_t(navExo)].kind==Kind::exoplanet){auto model=exoplanetSurface(objects[std::size_t(navExo)]);if(model.solid()&&localExo.position.length()*metresPerPc<3*model.radiusM){flight.cancel();pendingExo=-1;radialTarget=navExo;radialFlight=1;orbitZoom=false;}}
    else if(solarDetail(cam.position)){int id=nearestSolar();if(id&&(cam.position-bodyCenter(id)).length()*metresPerPc<3*solarBodyRadius(id)*1000.){flight.cancel();radialTarget=offset+id;radialFlight=1;orbitZoom=false;}}
   };
   auto enterTerrain=[&](int automaticId=0,std::optional<Vec> entryRelative=std::nullopt){
    if(terrain)return;
    // Legacy mapped Solar-System terrain is still used by its existing renderer.
    if(!automaticId&&selected>=0&&selected<offset)return;
    (void)entryRelative;
    if(automaticId==0&&selected>=0&&selected<offset&&objects[std::size_t(selected)].localBody&&objects[std::size_t(selected)].kind!=Kind::exoplanet){notice="No solid surface on this stellar object";return;}
    if(automaticId==0&&selected>=0&&selected<offset&&objects[std::size_t(selected)].kind==Kind::exoplanet&&!exoplanetSurface(objects[std::size_t(selected)]).solid()){notice="Model gas / ice giant: no solid surface";return;}
    deep=false;black=false;
    savedCamera=cam;savedSelected=selected;linkedBody=0;autoLinked=automaticId>0;if(automaticId>0)selected=offset+automaticId;surfaceName="Synthetic world";double radius=6371000;unsigned seed=42;effects=PlanetEffects{};
    if(selected>offset&&isLandable(selected-offset)){linkedBody=selected-offset;radius=solarBodyRadius(linkedBody)*1000;seed=unsigned(linkedBody+99);effects.profile=linkedBody;surfaceName=std::string(solarBodyName(linkedBody))+" / mapped color, synthetic relief";}
    TraceLog(LOG_INFO,"Planet entry: compatibility=%d",int(prefs.compatibility));terrain=true;flight.cancel();renderer.clearHits();surface.reset(radius,seed);surface.dem.reset();
    if(linkedBody==4){
     if(!triedMarsDem){triedMarsDem=true;marsDem=ElevationGrid::loadMola(std::filesystem::path(GetApplicationDirectory())/"data"/"elevation"/"mars-mola.img");if(marsDem)TraceLog(LOG_INFO,"MOLA Mars elevation loaded");else TraceLog(LOG_WARNING,"MOLA Mars elevation unavailable; synthetic relief");}
     surface.dem=marsDem;if(surface.dem)surfaceName="Mars / MOLA elevation + mapped color";
    }
    if(linkedBody==moonId){
     if(!triedLunarDem){triedLunarDem=true;lunarDem=ElevationGrid::loadLola(std::filesystem::path(GetApplicationDirectory())/"data"/"elevation"/"moon-lola.img");if(lunarDem)TraceLog(LOG_INFO,"LOLA lunar elevation loaded");else TraceLog(LOG_WARNING,"LOLA lunar elevation unavailable; synthetic relief");}
     surface.dem=lunarDem;if(surface.dem)surfaceName="Moon / LOLA elevation + mapped color";
    }
    effects.atmosphere=prefs.atmosphere;effects.clouds=prefs.clouds;surface.ocean=linkedBody==0&&prefs.ocean&&atmospherePreset(effects.profile).ocean;
    if(linkedBody>0){
     Vec rel=cam.position-bodyCenter(linkedBody);
     // Keep the entry position and view when already near the real globe.
     if(automaticId>0||rel.length()*metresPerPc<radius*4){
      surface.position=worldToBody(rel,linkedBody,jd)*metresPerPc;
      if(surface.position.length()<radius*.5)surface.position=Vec{1,0,0}*radius;
      Vec f=worldToBody(cam.forward(),linkedBody,jd).unit(),n=surface.north(),e=n.cross(surface.radial()).unit();
      surface.pitch=std::clamp(std::asin(std::clamp(f.dot(surface.radial()),-1.,1.)),-pi/2+.003,pi/2-.003);
      surface.yaw=std::atan2(f.dot(e),f.dot(n));
     }
     effects.actualSun=worldToBody(bodyCenter(linkedBody)*-1,linkedBody,jd).unit();
    }
    navExo=pendingExo=-1;
    surface.clampGround();notice.clear();
   };
   auto land=[&]{
    if(terrain){surface.roll=0;surface.descending=true;return;}
    if(selected<0){notice="Select a solid planet or moon first";return;}
    if(selected>=offset){if(!isLandable(selected-offset)){notice="No solid landing surface";return;}}
    else{const auto& o=objects[std::size_t(selected)];if(o.kind!=Kind::exoplanet||!exoplanetSurface(o).solid()){notice="No solid landing surface";return;}}
    rate=0;
    if(selected<offset){
     const auto& o=objects[std::size_t(selected)];if(o.orbitAu<=0){notice="Landing unavailable: orbital position unknown";return;}
     if(navExo!=selected||localExo.position.length()*metresPerPc>resolvedPlanetRatio*exoplanetSurface(o).radiusM)target(true);
     else{flight.cancel();pendingExo=-1;localFlightActive=false;}
     radialTarget=selected;radialFlight=-1;orbitZoom=false;notice.clear();return;
    }
    int id=selected-offset;double radius=solarBodyRadius(id)*1000.;
    if(navExo>=0||!resolvedPlanet((cam.position-bodyCenter(id)).length()*metresPerPc,radius))target(true);else flight.cancel();
    radialTarget=selected;radialFlight=-1;orbitZoom=false;notice.clear();

   };
   auto globalSurfaceCamera=[&](bool outside){
    ua::Camera c=savedCamera;if(linkedBody<=0)return c;
    Vec p=surface.position;
    if(outside&&p.length()<surface.radiusM*terrainExitRatio)p=surface.radial()*(surface.radiusM*terrainExitRatio);
    c.position=bodyCenter(linkedBody)+bodyToWorld(p/metresPerPc,linkedBody,jd);
    Vec direction=bodyToWorld(surface.forward(),linkedBody,jd).unit();
    c.lookAt(c.position+direction*(surface.radiusM/metresPerPc));
    c.speed=std::max(1e-10,surface.radiusM/metresPerPc*.1);return c;
   };
   auto leaveTerrain=[&]{if(terrain){
    cam=autoLinked?globalSurfaceCamera(true):savedCamera;selected=autoLinked?offset+linkedBody:savedSelected;
    terrain=false;linkedBody=0;autoLinked=false;renderer.clearHits();notice.clear();
   }};
   auto syncDeepPlanet=[&]{
    if(deepPlanetId>=0&&std::size_t(deepPlanetId)<deepSystem.size())
     deepSystemCam=galaxyPlanetLeave(deepPlanetCam,deepSystem[std::size_t(deepPlanetId)],jd);
   };
   auto releaseDeepPlanet=[&]{
    syncDeepPlanet();deepPlanetId=-1;deepRadial=0;deepPendingLand=-1;deepPlanetModel.reset();deepPlanetView.dem.reset();
   };
   auto syncDeepSystem=[&]{
    if(deepSystem.empty())return;
    syncDeepPlanet();
    deepCamera=deepSystemCam;
    deepCamera.position=(deepSystem.front().position+deepSystemCam.position)/deepRenderer.radiusPc();
    deepCamera.speed=deepSystemCam.speed/deepRenderer.radiusPc();
   };
   auto clearDeepSystem=[&]{
    releaseDeepPlanet();deepSystem.clear();deepSystemIds.clear();deepSystemFlight.cancel();deepBody=0;deepSystemLimit=0;renderer.clearHits();
   };
   auto exitDeepSystem=[&](bool forceOutside){
    if(deepSystem.empty())return;
    releaseDeepPlanet();
    if(forceOutside){
     Vec d=deepSystemCam.position.unit();if(d.length()==0)d={0,0,1};
     deepSystemCam.position=d*(deepSystemLimit*1.6);deepSystemCam.speed=deepSystemLimit*.2;deepSystemCam.lookAt({});
    }
    syncDeepSystem();clearDeepSystem();deepTarget.reset();deepRenderer.pinTarget(std::nullopt);notice.clear();
   };
   auto enterDeep=[&](bool continuous=false){
    if(deep&&!evolution)return;
    pendingGalaxyAddress.reset();
    evolution=false;
    if(terrain)leaveTerrain();
    black=false;deep=true;flight.cancel();renderer.clearHits();notice.clear();deepKind=DeepKind::spiral;modelSeed=42;deepDust=prefs.dust;deepStars=prefs.modelStars;modelLabel="Generic synthetic model";deepRenderer.configure("",{});deepTarget.reset();deepFlight.cancel();deepFrame.reset();deepGalaxyId.clear();clearDeepSystem();
    if(selected>=0&&selected<offset){const auto& o=objects[std::size_t(selected)];if(extendedObject(o.kind)){modelSeed=deepSeed(o.id);modelLabel="Illustration only: "+o.name;if(o.kind==Kind::nebula)deepKind=DeepKind::nebula;else if(o.kind==Kind::cluster||o.kind==Kind::galaxyCluster)deepKind=DeepKind::cluster;else if(o.kind==Kind::galaxy){deepRenderer.configure(o.id,catalogPath.parent_path(),&o);deepKind=deepRenderer.morphology();deepFrame=galaxyFrame(o,deepRenderer.radiusPc());deepGalaxyId=o.id;
     // HYG/Gaia are heliocentric Milky Way surveys; do not infer membership
     // of a foreground/background star in an external galaxy from projection.
     if(o.id=="Milky Way")deepRenderer.attachCatalog(*deepFrame,objects,observedCount);
     modelLabel=(deepRenderer.photographed()?"Survey image / inferred 3D: ":"Procedural galaxy: ")+o.name;}}}
    if(deepFrame&&(continuous||deepFrame->localPosition(cam.position).length()<galaxyExitRadius)){
     deepCamera=deepFrame->enter(cam);
    }else{
     deepCamera.position=deepRenderer.photographed()?Vec{0,2.4,.01}:Vec{.4,1.3,2.4};deepCamera.roll=0;deepCamera.lookAt({});deepCamera.speed=.6;
     if(deepRenderer.photographed())deepCamera.alignUp({0,0,-1});
    }
    navExo=pendingExo=-1;activeHost.clear();radialFlight=0;radialTarget=-1;orbitZoom=false;localFlightActive=false;
   };
   auto leaveDeep=[&](bool forceOutside){
    if(deep&&!evolution&&deepFrame)cam=galaxyExitCamera(*deepFrame,deepCamera,forceOutside);
    deepFrame.reset();deepGalaxyId.clear();deepTarget.reset();deepFlight.cancel();clearDeepSystem();deep=false;evolution=false;renderer.clearHits();
   };
   auto flyDeepStar=[&](const Object& o){
    if(!isProcedural(o)&&deepFrame){
     // Preserve catalog identity and use the existing observed-star/system
     // navigation, including real exoplanets, rather than inventing a GS system.
     auto it=std::find_if(objects.begin(),objects.begin()+observedCount,[&](const Object& candidate){return candidate.kind==Kind::star&&candidate.id==o.id&&!isProcedural(candidate);});
     if(it!=objects.begin()+observedCount){
      int index=int(it-objects.begin());leaveDeep(false);selected=index;filter=0;gaia=isGaia(objects[std::size_t(index)]);target(true);return;
     }
    }
    if(!deepSystem.empty()){syncDeepSystem();clearDeepSystem();}
    deepRenderer.pinTarget(o);
    deepTarget=o;double scale=deepRenderer.radiusPc();
    Vec target=o.position/scale;double radius=estimatedRadiusPc(o);
    double d=radius>0?std::max(1e-14,4*radius/scale):1./(pcAu*scale);
    Vec direction=(deepCamera.position-target).unit();if(direction.length()==0)direction={0,0,1};
    deepFlight.start(deepCamera,target+direction*d,target,d*.2,3);
   };
   auto approachDeepStar=[&]{
    if(deepKind>=DeepKind::cluster){notice="This model has no addressable galaxy stars";return;}
    deepRenderer.preparePopulation(deepKind,modelSeed);
    auto star=deepTarget?deepTarget:deepRenderer.nearest(deepCamera);
    if(star){flyDeepStar(*star);notice.clear();}
    else notice="No selectable star here; try another view";
   };
   auto openGalaxyAddress=[&](const GalaxyAddress& address){
    if(!prefs.proceduralUniverse){notice="Enable procedural universe for GS addresses";return;}
    auto q=lowercase(address.galaxy);
    auto it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return o.kind==Kind::galaxy&&lowercase(o.id)==q;});
    if(it==objects.end())it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return o.kind==Kind::galaxy&&lowercase(o.name)==q;});
    if(it==objects.end()){notice="Galaxy not found";return;}
    int index=int(it-objects.begin());
    if(address.index>=galaxyProfile(*it).population){notice="Galaxy star index out of range";return;}
    if(!deep||evolution||deepGalaxyId!=it->id){
     if(deep)leaveDeep(false);
     selected=index;filter=0;
     if(!enterGalaxyDistance(galaxyFrame(*it,galaxyProfile(*it).radiusPc),cam.position)){
      // Stage one uses the existing atlas flight, not an instantaneous jump.
      // Stage two begins after the galaxy-local frame is acquired.
      target(true);pendingGalaxyAddress=GalaxyAddress{it->id,address.index};
      notice="Flying to galaxy; then to addressed star";return;
     }
     enterDeep(true);
    }
    deepRenderer.preparePopulation(deepKind,modelSeed);
    if(auto star=deepRenderer.address(address.index)){flyDeepStar(*star);notice.clear();}
    else notice="Invalid or catalog-occupied galaxy star ID";
   };
   auto acquireDeepSystem=[&]{
    if(!deepTarget||!isProcedural(*deepTarget)||!deepSystem.empty()||deepFlight.active||deepKind>=DeepKind::cluster)return;
    Vec relative=deepCamera.position*deepRenderer.radiusPc()-deepTarget->position;
    // The host-centred camera takes over before AU-scale precision is lost.
    if(relative.length()>galaxySystemEntryPc*(1.+1e-8))return;
    auto generated=galaxyStarSystem(*deepTarget);if(generated.size()<2)return;
    deepSystem=std::move(generated);deepSystemIds.resize(deepSystem.size()-1);
    for(std::size_t i=0;i<deepSystemIds.size();++i)deepSystemIds[i]=i+1;
    deepSystemLimit=std::max(galaxySystemEntryPc,systemRadiusPc(deepSystem,deepSystemIds));
    deepSystemCam=deepCamera;deepSystemCam.position=relative;
    deepSystemCam.speed=deepCamera.speed*deepRenderer.radiusPc();
    deepSystemFlight.cancel();deepBody=0;renderer.clearHits();notice.clear();
   };
   auto deepBodyCenter=[&](int i){return i==0?Vec{}:exoplanetOffsetAt(deepSystem.at(std::size_t(i)),jd);};
   auto deepBodyRadius=[&](int i){
    const auto& o=deepSystem.at(std::size_t(i));
    return o.kind==Kind::star?estimatedRadiusPc(o):std::max(1.,o.radiusKm)/(auKm*pcAu);
   };
   auto flyDeepBody=[&]{
    if(deepBody<0||std::size_t(deepBody)>=deepSystem.size())return;
    releaseDeepPlanet();
    rate=0;Vec center=deepBodyCenter(deepBody);double radius=deepBodyRadius(deepBody);
    Vec direction=(deepSystemCam.position-center).unit();if(direction.length()==0)direction={0,0,1};
    double d=std::max(4*radius,1e-14);
    deepSystemFlight.start(deepSystemCam,center+direction*d,center,d*.2,2);
   };
   auto deepGround=[&](Vec d){
    const auto& model=*deepPlanetModel;double bed=model.height(d);
    return model.radiusM+bed+(prefs.ocean?model.waterDepth(d,bed):0.);
   };
   auto acquireDeepPlanet=[&]{
    if(deepPlanetId>=0||deepSystemFlight.active||deepBody<=0||std::size_t(deepBody)>=deepSystem.size())return;
    const auto& p=deepSystem[std::size_t(deepBody)];
    if(p.kind!=Kind::exoplanet)return;
    const double radius=std::max(1.,p.radiusKm)*1000.;
    if(!resolvedPlanet((deepSystemCam.position-deepBodyCenter(deepBody)).length()*metresPerPc,radius))return;
    auto model=exoplanetSurface(p);if(!model.solid()){deepPendingLand=-1;return;}
    deepPlanetId=deepBody;deepPlanetModel=model;deepPlanetCam=galaxyPlanetEnter(deepSystemCam,p,jd);
    deepPlanetCam.position=constrainPlanetFlight(deepPlanetCam.position,deepPlanetCam.position,model.radiusM,deepGround);
    deepPlanetCam.speed=std::clamp(deepPlanetCam.speed,1.7,planetFlightSpeed(deepPlanetCam.position.length()-deepGround(deepPlanetCam.position.unit())));
    deepPlanetView.reset(model.radiusM,model.seed);deepPlanetView.dem=exoElevation(model);
    deepRadial=deepPendingLand==deepPlanetId?-1:0;deepPendingLand=-1;
    renderer.clearHits();
   };
   auto landDeepPlanet=[&]{
    if(deepSystem.empty()||deepBody<=0||std::size_t(deepBody)>=deepSystem.size()||deepSystem[std::size_t(deepBody)].kind!=Kind::exoplanet||
       !exoplanetSurface(deepSystem[std::size_t(deepBody)]).solid()){notice="Select a solid procedural planet or moon";return;}
    rate=0;notice.clear();
    if(deepPlanetId==deepBody){deepRadial=-1;return;}
    releaseDeepPlanet();deepPendingLand=deepBody;
    acquireDeepPlanet();
    if(deepPlanetId<0){flyDeepBody();deepPendingLand=deepBody;}
   };
   auto ascendDeepPlanet=[&]{
    if(deepPlanetId<0)return false;
    rate=0;deepRadial=1;deepPendingLand=-1;deepSystemFlight.cancel();notice.clear();return true;
   };
   auto enterEvolution=[&]{
    if(terrain)leaveTerrain();clearDeepSystem();deepTarget.reset();deepFlight.cancel();
    black=false;deep=true;evolution=true;evolutionAge=0.;evolutionTime=0.;evolutionPlaying=false;evolutionZoom=1.;flight.cancel();renderer.clearHits();notice.clear();
   };
   auto enterBlack=[&]{
    if(black)return;clearDeepSystem();deepTarget.reset();deepFlight.cancel();
    if(terrain)leaveTerrain();
    deep=false;black=true;flight.cancel();renderer.clearHits();notice.clear();blackView=BlackHoleView{};blackView.quality=quality;blackView.lensing=prefs.lensing;blackView.disk=prefs.disk;blackView.shift=prefs.shift;blackView.motion=prefs.diskMotion;
    if(selected>=0&&selected<offset){const auto& o=objects[std::size_t(selected)];if(o.id=="Sgr A*")blackView.massPreset=1;else if(o.id=="M87*")blackView.massPreset=2;}
   };
   preset(2,true);
   const auto configPath=settingsPath();
   auto applyQuality=[&]{budget=quality==0?8192:quality==1?32768:131072;patchBudget=quality==0?64:quality==1?180:360;raySteps=quality==0?24:quality==1?48:80;blackView.quality=quality;modelCount=std::min<std::size_t>(budget,65536);};
   auto capture=[&]{
    Settings s;s.camera=terrain?(autoLinked?globalSurfaceCamera(false):savedCamera):cam;
    s.camera.speed=std::clamp(s.camera.speed,1e-10,1e11);
    int id=!terrain&&!deep&&!black?navExo:-1;
    if(id>=0){const auto& o=objects[std::size_t(id)];s.exoplanet=ExoBookmark{o.id,o.source,localExo,false};}
    s.jd=jd;s.quality=quality;s.automatic=autoQuality;s.gaia=gaia;s.physical=physical;s.hud=hud;s.prefs=prefs;s.prefs.fullscreen=IsWindowFullscreen();return s;
   };
   auto save=[&]{return saveSettings(configPath,capture());};
   auto applySettings=[&](const Settings& s){
    bool resize=prefs.windowSize!=s.prefs.windowSize;
    prefs=s.prefs;if(observedOnly)prefs.proceduralUniverse=false;
    if(!prefs.proceduralUniverse&&selected>=0&&selected<offset&&isProcedural(objects[std::size_t(selected)])){if(terrain)leaveTerrain();selected=-1;navExo=pendingExo=-1;flight.cancel();}
    quality=s.quality;autoQuality=s.automatic;gaia=s.gaia&&gaiaAvailable;physical=s.physical;hud=s.hud;applyQuality();
    effects.atmosphere=prefs.atmosphere;effects.clouds=prefs.clouds;
    surface.ocean=linkedBody==0&&prefs.ocean&&atmospherePreset(effects.profile).ocean;surface.clampGround();
    deepDust=prefs.dust;deepStars=prefs.modelStars;blackView.lensing=prefs.lensing;blackView.disk=prefs.disk;blackView.shift=prefs.shift;blackView.motion=prefs.diskMotion;
    if(prefs.vsync)SetWindowState(FLAG_VSYNC_HINT);else ClearWindowState(FLAG_VSYNC_HINT);
    SetTargetFPS(prefs.fps);
    if(IsWindowFullscreen()&&(!prefs.fullscreen||resize))ToggleFullscreen();
    if(resize&&!IsWindowFullscreen()){const int ww[]={960,1280,1600,1920,3000},hh[]={540,800,900,1080,2000};SetWindowSize(ww[prefs.windowSize],hh[prefs.windowSize]);}
    if(prefs.fullscreen&&!IsWindowFullscreen())ToggleFullscreen();
    renderer.clearHits();
   };
   auto updateSectors=[&](bool force=false){
    if(!sectors)return;
    const bool enabled=prefs.proceduralUniverse;
    if(!force&&enabled&&(terrain||deep||black||flight.active||navExo>=0||pendingExo>=0||!activeHost.empty()))return;
    auto selection=[&]()->std::pair<std::string,std::optional<Vec>>{
     if(selected>=0&&std::size_t(selected)>=staticCount&&selected<offset&&std::size_t(selected)<objects.size()){
      const auto& o=objects[std::size_t(selected)];return {o.id,o.position};
     }return {};
    };
    auto publish=[&](SectorSnapshot result){
     auto [selectedId,pin]=selection();(void)pin;
     if(enabled&&!selectedId.empty()&&std::none_of(result.population.objects.begin(),result.population.objects.end(),[&](const Object& o){return o.id==selectedId;})){
      // The user selected a star after this request began. Keep the old
      // tail until a snapshot containing the new pinned system is ready.
      requestedSectors=false;return;
     }
     residentSectors=result.resident;galaxyDetail=std::move(result.lod);renderer.invalidateGalaxy();
     if(result.revision==publishedRevision)return;
     publishedRevision=result.revision;renderer.invalidateCatalog();
     for(const auto& key:streamedHosts)exoplanetSystems.erase(key);
     streamedHosts.clear();objects.resize(staticCount);
     streamedCounts=result.population.counts;
     objects.insert(objects.end(),std::make_move_iterator(result.population.objects.begin()),std::make_move_iterator(result.population.objects.end()));
     for(std::size_t i=staticCount;i<objects.size();++i){const auto& o=objects[i];if(o.kind!=Kind::exoplanet&&!o.localBody)continue;
      auto [it,inserted]=exoplanetSystems.try_emplace(o.hostName);if(inserted)streamedHosts.push_back(o.hostName);it->second.push_back(i);
     }
     streamedIndex.reset();if(streamedCounts.total())streamedIndex.emplace(objects,true,staticCount,true);
     if(!selectedId.empty()){
      auto it=std::find_if(objects.begin()+staticCount,objects.end(),[&](const Object& o){return o.id==selectedId;});
      selected=it==objects.end()?-1:int(it-objects.begin());
     }
     planetViewId=-1;planetViewDem.reset();
    };
    if(sectorJob.valid()){
     if(!force&&sectorJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
     try{auto result=sectorJob.get();if(!force&&enabled==lastSectorEnabled)publish(std::move(result));}
     catch(const std::exception& e){TraceLog(LOG_WARNING,"Sector worker: %s",e.what());requestedSectors=false;}
    }
    auto [selectedId,pin]=selection();(void)selectedId;
    bool samePin=pin.has_value()==lastSectorPin.has_value()&&(!pin||(*pin-*lastSectorPin).length()<1e-10);
    if(!force&&requestedSectors&&enabled==lastSectorEnabled&&quality==lastSectorQuality&&samePin&&(!enabled||(cam.position-lastSectorRequest).length()<8.))return;
    if(!force&&GetTime()-lastSectorUpdate<.35&&enabled==lastSectorEnabled)return;
    lastSectorUpdate=GetTime();lastSectorRequest=cam.position;lastSectorPin=pin;lastSectorEnabled=enabled;lastSectorQuality=quality;requestedSectors=true;
    auto work=[&,position=cam.position,enabled,pin,lodBudget=std::size_t(quality==0?512:quality==1?2048:4096)]{
     if(sectors->update(position,enabled,pin))++workerRevision;
     SectorSnapshot result;result.revision=workerRevision;result.resident=sectors->residentCount();result.population=sectors->population();
     if(enabled)result.lod=sectors->hierarchy(position,lodBudget);return result;
    };
    if(force){try{publish(work());}catch(const std::exception& e){requestedSectors=false;TraceLog(LOG_WARNING,"Sector restore: %s",e.what());}}
    else sectorJob=std::async(std::launch::async,std::move(work));
   };
   auto restore=[&]{
    auto s=loadSettings(configPath);if(!s)return false;
    pendingGalaxyAddress.reset();radialFlight=0;radialTarget=-1;navExo=pendingExo=-1;activeHost.clear();terrain=deep=black=false;linkedBody=0;autoLinked=false;flight.cancel();selected=-1;filter=0;cam=s->camera;jd=s->jd;rate=0;applySettings(*s);
    updateSectors(true);
    if(s->exoplanet){
     const auto& b=*s->exoplanet;
     auto it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return (o.kind==Kind::exoplanet||o.localBody)&&o.orbitAu>0&&o.id==b.objectId&&o.source==b.source&&(prefs.proceduralUniverse||!isProcedural(o));});
     if(it!=objects.end()){
      const auto model=exoplanetSurface(*it);double rad=it->kind==Kind::exoplanet?model.radiusM/metresPerPc:std::max(1.,it->radiusKm)/(auKm*pcAu),ratio=b.local.position.length()/rad;
      if(ratio>=.5&&b.local.position.length()<1.&&(!b.surface||(it->kind==Kind::exoplanet&&model.solid()&&ratio<=2000))){
       selected=navExo=int(it-objects.begin());localExo=b.local;syncExo();
       if(it->kind==Kind::exoplanet&&model.solid()&&ratio<1.02){localPlanetView(navExo);localExo.position=exoWorldVector(exoOrbit(navExo),jd,planetView.position/metresPerPc);syncExo();}
       else if((it->kind!=Kind::exoplanet||!model.solid())&&ratio<1.006){localExo.position=localExo.position.unit()*(rad*1.08);syncExo();}
       return true;
      }
     }
     // The catalogue can change between runs. Never restore an unrelated object.
     TraceLog(LOG_WARNING,"Saved exoplanet unavailable; restored approximate atlas position");
    }
    return true;
   };
   auto openSettings=[&]{settingsMenu.open(capture());menuOpen=true;searching=false;notice.clear();TraceLog(LOG_INFO,"Settings opened");};
   applyQuality();
   if(!smoke&&!inputTest&&!safeLaunch)restore();
   if(safeLaunch){prefs.proceduralUniverse=false;prefs.pathTracing=false;prefs.compatibility=true;prefs.hdr=false;quality=0;applyQuality();}
   while(!WindowShouldClose()){
    float dt=GetFrameTime();int w=GetScreenWidth(),h=GetScreenHeight();Vec previousPosition=cam.position,previousLocal=localExo.position;int previousNav=navExo;double previousJD=jd;bool beganTerrain=terrain;
    float uiZoom=float(std::min({prefs.uiScale,w/700.,h/480.}));int uw=int(w/uiZoom),uh=int(h/uiZoom);
    auto uiText=[&](const char* str,int x,int y,int size,Color color){ua::drawUiText(str,x,y,std::max(10,int(std::round(size*prefs.fontScale))),color);};
    if(smoke>0&&frames>0&&frames%smoke==0){int stage=frames/smoke;if(stage==1)preset(3,true);else if(stage==2)preset(4,true);else if(stage==3)preset(1,true);else if(stage==4){prefs.compatibility=false;enterTerrain();}else if(stage==5){surface.position=surface.radial()*(surface.groundRadius()+2);surface.pitch=-.18;}else if(stage==6){enterDeep();deepKind=DeepKind::spiral;}else if(stage==7){deepKind=DeepKind::elliptical;}else if(stage==8){deepKind=DeepKind::irregular;}else if(stage==9){deepKind=DeepKind::cluster;}else if(stage==10){deepKind=DeepKind::nebula;deepCamera.position={0,0,.4};deepCamera.lookAt({0,0,0});}else if(stage==11){enterBlack();blackView.quality=0;blackView.motion=false;}else if(stage==12){blackView.lensing=false;}else if(stage==13){openSettings();}else if(stage==14){settingsMenu.tab(2);}else if(stage==15){settingsMenu.tab(6);}else if(stage==16){settingsMenu.tab(8);}else if(stage==17){menuOpen=false;black=false;deep=false;terrain=false;selected=offset+3;go(bodyCenter(3),bodyFocusDistance(planets[2].radiusKm),true);}else if(stage==18){selected=offset+4;go(eclipticToWorld(planetPosition(planets[3],jd)),bodyFocusDistance(planets[3].radiusKm),true);}else if(stage==19){menuOpen=false;terrain=false;deep=false;black=false;Vec center=bodyCenter(4);cam.position=center+Vec{.7,.4,.6}.unit()*(planets[3].radiusKm*1000/metresPerPc*terrainEnterRatio);cam.lookAt(center);prefs.compatibility=true;enterTerrain(4);TraceLog(LOG_INFO,"Mars terrain smoke: profile=%d radius ratio=%.4f",effects.profile,surface.position.length()/surface.radiusM);}else if(stage==20){leaveTerrain();}else if(stage==21){selected=offset+2;go(bodyCenter(2),bodyFocusDistance(planets[1].radiusKm),true);}else if(stage==22){selected=offset+5;go(bodyCenter(5),bodyFocusDistance(planets[4].radiusKm),true);}else if(stage==23){selected=offset+8;go(bodyCenter(8),bodyFocusDistance(planets[7].radiusKm),true);}else if(stage==24){selected=offset+moonId;go(bodyCenter(moonId),bodyFocusDistance(moonRadiusKm),true);}else if(stage==25){selected=offset+6;go(bodyCenter(6),bodyFocusDistance(solarBodyRadius(6))*1.6,true);}else if(stage==26){selected=offset+3;Vec p=bodyCenter(3);go(p,bodyFocusDistance(solarBodyRadius(3)),true);cam.position=p+p.unit()*bodyFocusDistance(solarBodyRadius(3));cam.lookAt(p);}else if(stage==27){Vec c=bodyCenter(moonId);cam.position=c+Vec{.7,.4,.6}.unit()*(moonRadiusKm*1000/metresPerPc*terrainEnterRatio);cam.lookAt(c);prefs.compatibility=true;enterTerrain(moonId);}else if(stage==28){leaveTerrain();}else if(stage>=29&&stage<=33){int id=firstOuterMoon+stage-29;selected=offset+id;go(bodyCenter(id),bodyFocusDistance(solarBodyRadius(id)),true);}else if(stage==34){openSettings();settingsMenu.tab(9);}else if(stage==35){settingsMenu.tab(7);}else if(stage==36){menuOpen=false;prefs.pathTracing=true;prefs.pathScale=.25;prefs.pathBounces=4;prefs.reflectedLight=true;hud=false;selected=offset+3;Vec p=bodyCenter(3);go(p,bodyFocusDistance(solarBodyRadius(3)),true);cam.position=p-p.unit()*bodyFocusDistance(solarBodyRadius(3));cam.lookAt(p);}else if(stage==37){selected=offset+moonId;Vec p=bodyCenter(moonId);go(p,bodyFocusDistance(moonRadiusKm),true);cam.position=p+(bodyCenter(3)-p).unit()*bodyFocusDistance(moonRadiusKm);cam.lookAt(p);}else if(stage==38){prefs.pathTracing=false;hud=true;openSettings();settingsMenu.tab(9);}else if(stage==39){menuOpen=false;prefs.pathTracing=true;prefs.pathScale=.25;prefs.pathBounces=3;prefs.compatibility=true;hud=false;selected=offset+4;Vec p=bodyCenter(4);go(p,bodyFocusDistance(solarBodyRadius(4)),true);cam.position=p-p.unit()*(solarBodyRadius(4)*1000/metresPerPc*terrainEnterRatio);cam.lookAt(p);enterTerrain(4);}else if(stage==40){surface.pitch=-pi/2+.03;}else if(stage==41){prefs.pathTracing=false;prefs.hdr=true;prefs.bloom=true;prefs.exposure=0;hud=false;selected=offset;go({},bodyFocusDistance(695700),true);}else if(stage==42){auto it=std::find_if(objects.begin(),objects.end(),[](const Object& o){return o.kind==Kind::star&&o.id!="Sun"&&!isGaia(o)&&estimatedRadiusPc(o)>0&&o.distancePc<100;});if(it!=objects.end()){selected=int(it-objects.begin());go(it->position,estimatedRadiusPc(*it)*4,true);}else{selected=offset;go({},bodyFocusDistance(695700),true);}filter=1;gaia=false;}else if(stage==43){selected=-1;}else break;}
    science.poll();
    if(!smoke&&!inputTest&&IsKeyPressed(KEY_F8)){sciencePanel=!sciencePanel;if(!sciencePanel&&science.prompt())science.choose(0);}
    if(sciencePanel){
     BeginDrawing();ClearBackground(Color{8,14,25,255});
     int x=24,y=28;
     ua::drawUiText("Scientific surface maps",x,y,26,RAYWHITE);
     ua::drawUiText("NASA / USGS: Earth, Mars, Moon and Mercury",x,y+40,18,LIGHTGRAY);
     ua::drawUiText("Optional manual download, GDAL setup and installation",x,y+68,16,LIGHTGRAY);
     ua::drawUiText("Large downloads and disk usage. Existing maps remain available.",x,y+96,15,ORANGE);
     ua::drawUiText("32K: allow 45+ GiB; 64K: allow 75+ GiB (estimate).",x,y+122,15,LIGHTGRAY);
     ua::drawUiText(science.status().substr(0,80).c_str(),x,y+152,15,SKYBLUE);
     if(science.status().size()>80)ua::drawUiText(science.status().substr(80,80).c_str(),x,y+174,14,SKYBLUE);
     if(science.available()&&!science.running()){
      if(button({float(x),float(y+208),300,32},"Install 32K / resume")){science.choose(32768);sciencePanel=false;}
      if(button({float(x),float(y+248),300,32},"Install 64K / resume")){science.choose(65536);sciencePanel=false;}
     }
     if(science.available()&&button({float(x),float(y+288),300,32},"Pause scientific downloads")){science.choose(0);sciencePanel=false;}
     if(!science.available())ua::drawUiText("Use the full Windows package, not just the EXE.",x,y+232,16,ORANGE);
     if(button({float(x),float(y+328),300,32},"Continue to simulator (F8)")){if(science.prompt())science.choose(0);sciencePanel=false;}
     if(IsKeyPressed(KEY_ESCAPE)){if(science.prompt())science.choose(0);sciencePanel=false;}
     EndDrawing();++frames;continue;
    }
    if(!smoke&&(IsKeyPressed(KEY_F10)||IsKeyPressed(KEY_ESCAPE))){
     if(menuOpen){menuOpen=false;TraceLog(LOG_INFO,"Settings closed");}
     else if(searching)searching=false;else openSettings();
     // Never continue without EndDrawing: raylib polls input at frame end.
     BeginDrawing();ClearBackground(Color{8,14,25,255});ua::drawUiText(menuOpen?"Opening settings...":"Returning to simulator...",24,24,20,RAYWHITE);EndDrawing();++frames;
     continue;
    }
    if(menuOpen){
     BeginDrawing();auto action=settingsMenu.draw(gaiaAvailable,prefs.uiScale,prefs.fontScale);EndDrawing();++frames;
     if(inputTest&&frames%30==0)TraceLog(LOG_INFO,"INPUT heartbeat settings");
     if(smoke>0&&frames%smoke==0)TakeScreenshot(TextFormat("native-smoke-%d.png",frames/smoke-1));
     if(action==MenuAction::apply||action==MenuAction::accept){applySettings(settingsMenu.draft());if(!smoke&&!inputTest&&!safeLaunch&&!save())notice="Settings save failed";if(action==MenuAction::accept){menuOpen=false;TraceLog(LOG_INFO,"Settings closed");}}
     if(action==MenuAction::cancel){menuOpen=false;TraceLog(LOG_INFO,"Settings closed");}
     if(action==MenuAction::quit)break;
     if(inputTest&&frames>3600)break;
     continue;
    }
    if(!smoke&&!inputTest&&!safeLaunch&&IsKeyPressed(KEY_F5))notice=save()?"Settings saved":"Settings save failed";
    if(!smoke&&!inputTest&&!safeLaunch&&IsKeyPressed(KEY_F9))notice=restore()?"Settings restored":"No valid saved settings";
    if(!smoke){int next=adaptive.update(dt,quality,autoQuality,prefs.fps);if(next!=quality){quality=next;applyQuality();}}
    if(IsKeyPressed(KEY_ESCAPE)){if(searching)searching=false;else break;}
    if(IsKeyPressed(KEY_F11)){ToggleFullscreen();prefs.fullscreen=IsWindowFullscreen();}
    if(IsKeyPressed(KEY_B)&&!searching){if(black){black=false;renderer.clearHits();}else if(deep){if(!evolution&&!deepSystem.empty()){if(!ascendDeepPlanet())exitDeepSystem(true);}else leaveDeep(true);}else if(terrain)leaveTerrain();else ascend();}
    if(IsKeyPressed(KEY_SLASH)){searching=true;search.clear();notice.clear();while(GetCharPressed()>0){}}
    if(searching){
     if((IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL))&&IsKeyPressed(KEY_V)){
      if(const char* clipboard=GetClipboardText())for(const unsigned char* p=reinterpret_cast<const unsigned char*>(clipboard);*p&&search.size()<240;++p)if(*p>=32&&*p<=126)search+=char(*p);
      while(GetCharPressed()>0){}
     }
     int c;while((c=GetCharPressed())>0)if(c>=32&&c<=126&&search.size()<240)search+=char(c);
     if(IsKeyPressed(KEY_BACKSPACE)&&!search.empty())search.pop_back();
     if(IsKeyPressed(KEY_ENTER)){searching=false;
      if(auto address=parseGalaxyAddress(search))openGalaxyAddress(*address);
      else if(deep&&!evolution&&deepKind<DeepKind::cluster){
       if(auto known=deepRenderer.catalogStar(search)){flyDeepStar(*known);notice.clear();}
       else try{auto s=search;auto pos=s.rfind('-');if(s.rfind("GS-",0)==0&&pos!=std::string::npos)s=s.substr(pos+1);std::size_t used=0;auto id=std::stoull(s,&used);
        auto o=used==s.size()&&s[0]!='-'?deepRenderer.address(id):std::nullopt;
        if(o&&search.rfind("GS-",0)==0&&o->id!=search)o.reset();
        if(o){flyDeepStar(*o);notice.clear();}else notice="Invalid or catalog-occupied galaxy star ID";
       }catch(const std::exception&){notice="Enter a GS ID or exact catalog star name/ID";}
      }else{selected=-1;auto q=lowercase(search);
      if(!q.empty()){
       if(q=="sun")selected=offset;
       else for(int id=moonId;id<=lastSolarBody;++id)if(q==lowercase(solarBodyName(id))){selected=offset+id;break;}
       if(selected<0)for(std::size_t i=0;i<planets.size();++i)if(lowercase(planets[i].name)==q||(i==2&&q=="earth")){selected=offset+int(i)+1;break;}
       if(selected<0){auto it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return (prefs.proceduralUniverse||!isProcedural(o))&&(lowercase(o.name)==q||lowercase(o.id)==q);});if(it==objects.end())it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return (prefs.proceduralUniverse||!isProcedural(o))&&lowercase(o.name+" "+o.id).find(q)!=std::string::npos;});if(it!=objects.end()){selected=int(it-objects.begin());if(it->kind==Kind::star&&it->id!="Sun"&&!isProcedural(*it))gaia=isGaia(*it);}}
       if(selected>=0){filter=0;target();notice.clear();}else notice="No matching object";
      }
     }}
    }else{
     if(IsKeyPressed(KEY_ONE))preset(1);if(IsKeyPressed(KEY_TWO))preset(2);if(IsKeyPressed(KEY_THREE))preset(3);if(IsKeyPressed(KEY_FOUR))preset(4);if(IsKeyPressed(KEY_SIX))enterDeep();if(IsKeyPressed(KEY_SEVEN))enterBlack();if(IsKeyPressed(KEY_EIGHT))preset(8);if(IsKeyPressed(KEY_NINE))enterEvolution();
     if(IsKeyPressed(KEY_O)&&!terrain&&!deep&&!black)ascend();if(IsKeyPressed(KEY_H))hud=!hud;if(IsKeyPressed(KEY_I))inspector.expanded=!inspector.expanded;if(IsKeyPressed(KEY_Z))focus();if(IsKeyPressed(KEY_P)&&!terrain&&!deep&&!black)land();if(IsKeyPressed(KEY_F)&&!terrain&&!deep)target(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));if(IsKeyPressed(KEY_HOME))preset(2);
     if(IsKeyPressed(KEY_TAB)&&!terrain&&!deep){filter=(filter+1)%(kindCount+1);selected=-1;renderer.clearHits();}
     if(IsKeyPressed(KEY_G)&&gaiaAvailable&&!terrain&&!deep&&!black){gaia=!gaia;selected=-1;renderer.clearHits();}
     if(IsKeyPressed(KEY_U)&&!terrain&&!deep&&!black&&!observedOnly){
       prefs.proceduralUniverse=!prefs.proceduralUniverse;
       if(!prefs.proceduralUniverse&&selected>=0&&selected<offset&&isProcedural(objects[std::size_t(selected)])){selected=-1;navExo=pendingExo=-1;flight.cancel();}
       renderer.clearHits();notice=prefs.proceduralUniverse?"Procedural universe ON (fictional)":"Observed catalog only";
      }
      if(IsKeyPressed(KEY_L)){quality=(quality+1)%3;autoQuality=false;applyQuality();}
     if(IsKeyPressed(KEY_SPACE)&&!black&&!(deep&&evolution))rate=rate==0?prefs.timeRate:0;if(IsKeyPressed(KEY_LEFT_BRACKET))rate=rate==0?-1:rate-30;if(IsKeyPressed(KEY_RIGHT_BRACKET))rate=rate==0?1:rate+30;rate=std::clamp(rate,-365.,365.);
     if(IsKeyPressed(KEY_R))physical=!physical;
     if(!terrain&&!deep&&!black&&(navExo>=0||solarDetail(cam.position))){if(IsKeyPressed(KEY_T))prefs.atmosphere=!prefs.atmosphere;if(IsKeyPressed(KEY_C))prefs.clouds=!prefs.clouds;if(IsKeyPressed(KEY_V))prefs.ocean=!prefs.ocean;}
     auto delta=GetMouseDelta();delta.x*=float(prefs.sensitivity);delta.y*=float(prefs.sensitivity*(prefs.invertY?-1:1));float wheel=GetMouseWheelMove();
     auto pointer=GetMousePosition();bool inspectorVisible=hud&&!deep&&!black&&selected>=0;
     bool inspectorHover=inspectorVisible&&inspectorRect(uw,uh,inspector.expanded).contains(pointer.x/uiZoom,pointer.y/uiZoom);
     if(inspectorHover){wheel=0;delta={};}
     if(black){
      if(IsKeyPressed(KEY_M))blackView.massPreset=(blackView.massPreset+1)%3;
      if(IsKeyPressed(KEY_T))prefs.lensing=blackView.lensing=!blackView.lensing;
      if(IsKeyPressed(KEY_C))prefs.disk=blackView.disk=!blackView.disk;
      if(IsKeyPressed(KEY_V))prefs.shift=blackView.shift=!blackView.shift;
      if(IsKeyPressed(KEY_SPACE))prefs.diskMotion=blackView.motion=!blackView.motion;
      if(IsKeyPressed(KEY_O)){blackView=BlackHoleView{};blackView.quality=quality;}
      blackView.radius=std::clamp(blackView.radius*std::exp(-wheel*.12),24.,100.);
      if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))blackView.inclination=std::clamp(blackView.inclination-delta.y*.006,0.,85*pi/180);
      blackView.inclination=std::clamp(blackView.inclination+(int(IsKeyDown(KEY_K))-int(IsKeyDown(KEY_J)))*dt*.6,0.,85*pi/180);
      blackView.brightness=std::clamp(blackView.brightness+(int(IsKeyDown(KEY_E))-int(IsKeyDown(KEY_Q)))*dt,.2,3.);
      if(blackView.motion)blackView.time=std::fmod(blackView.time+std::clamp(double(dt),0.,.1),10000.);
     }else if(deep&&evolution){
      if(IsKeyPressed(KEY_M)){evolutionMass=evolutionMass<2.?12.:evolutionMass<20.?28.:1.;evolutionAge=0.;}
      if(IsKeyPressed(KEY_SPACE))evolutionPlaying=!evolutionPlaying;
      if(IsKeyPressed(KEY_T))evolutionMagnetic=!evolutionMagnetic;
      if(IsKeyPressed(KEY_O)){evolutionAge=0.;evolutionTime=0.;evolutionPlaying=false;}
      evolutionAge=std::clamp(evolutionAge+(int(IsKeyDown(KEY_RIGHT))-int(IsKeyDown(KEY_LEFT)))*dt*.12+(evolutionPlaying?dt*.035:0.),0.,1.);
      if(evolutionAge>=1.)evolutionPlaying=false;
      evolutionTime+=std::clamp(double(dt),0.,.1);
      evolutionZoom=std::clamp(evolutionZoom*std::exp(wheel*.15),.3,4.);
     }else if(deep&&!deepSystem.empty()){
      const int previousDeepBody=deepBody;
      if(IsKeyPressed(KEY_PAGE_UP))deepBody=(deepBody+1)%int(deepSystem.size());
      if(IsKeyPressed(KEY_PAGE_DOWN))deepBody=(deepBody+int(deepSystem.size())-1)%int(deepSystem.size());
      if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){
       auto p=GetMousePosition();
       if(!hud||((p.x/uiZoom>370||p.y/uiZoom>365)&&(p.x/uiZoom<uw-160||p.y/uiZoom>42+15*29))){
        auto hit=renderer.pick(p.x,p.y);if(hit&&*hit<deepSystem.size())deepBody=int(*hit);
       }
      }
      if(previousDeepBody!=deepBody){releaseDeepPlanet();deepSystemFlight.cancel();}
      if(IsKeyPressed(KEY_F))flyDeepBody();
      if(IsKeyPressed(KEY_P))landDeepPlanet();
      if(IsKeyPressed(KEY_T))prefs.atmosphere=!prefs.atmosphere;
      if(IsKeyPressed(KEY_C))prefs.clouds=!prefs.clouds;
      if(IsKeyPressed(KEY_V))prefs.ocean=!prefs.ocean;
      if(IsKeyPressed(KEY_O)&&!ascendDeepPlanet()){
       deepPendingLand=-1;
       deepSystemFlight.cancel();deepBody=0;deepSystemCam.position={.4,.5,1};
       deepSystemCam.position=deepSystemCam.position.unit()*std::min(deepSystemLimit*.6,40./pcAu);
       deepSystemCam.lookAt({});deepSystemCam.speed=deepSystemCam.position.length()*.15;
      }
      int f=int(IsKeyDown(KEY_W))-int(IsKeyDown(KEY_S)),r=int(IsKeyDown(KEY_D))-int(IsKeyDown(KEY_A)),u=int(IsKeyDown(KEY_E))-int(IsKeyDown(KEY_Q));
      if(f||r||u||wheel){deepSystemFlight.cancel();deepPendingLand=-1;deepRadial=0;}
      if(deepPlanetId>=0){
       auto& model=*deepPlanetModel;
       if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))deepPlanetCam.turn(delta.x,delta.y);
       deepPlanetCam.turn((int(IsKeyDown(KEY_RIGHT))-int(IsKeyDown(KEY_LEFT)))*dt*180,(int(IsKeyDown(KEY_DOWN))-int(IsKeyDown(KEY_UP)))*dt*180);
       deepPlanetCam.roll=std::remainder(deepPlanetCam.roll+(int(IsKeyDown(KEY_K))-int(IsKeyDown(KEY_J)))*dt*.7,2*pi);
       Vec old=deepPlanetCam.position,radial=old.unit();
       if(radial.length()==0)radial={1,0,0};
       double altitude=old.length()-deepGround(radial);
       deepPlanetCam.speed=std::clamp(deepPlanetCam.speed*std::exp(wheel*.25),1.7,planetFlightSpeed(altitude));
       Vec direction=deepPlanetCam.forward()*f+deepPlanetCam.right()*r+radial*u;
       Vec next=old+direction.unit()*deepPlanetCam.speed*std::clamp(double(dt*prefs.movement),0.,.1)*(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?5.:1.);
       next=constrainPlanetFlight(old,next,model.radiusM,deepGround);
       if(deepRadial){
        Vec d=next.unit();double target=deepRadial<0?deepGround(d)+2.:model.radiusM*160.;
        double distance=radialFlightStep(next.length(),target,dt);next=d*distance;
        if(distance==target){
         if(deepRadial<0){Vec tangent=deepPlanetCam.forward()-d*deepPlanetCam.forward().dot(d);
          if(tangent.length()<1e-5)tangent=deepPlanetCam.right();
          deepPlanetCam.position=next;deepPlanetCam.lookAt(next+tangent.unit());deepPlanetCam.alignUp(d);deepPlanetCam.speed=1.7;}
         else deepPlanetCam.speed=model.radiusM*.5;
         deepRadial=0;
        }
       }
       deepPlanetCam.position=next;syncDeepPlanet();
       if(next.length()>=model.radiusM*160.)releaseDeepPlanet();
      }else{
      if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)){deepSystemCam.turn(delta.x,delta.y);deepSystemFlight.cancel();deepPendingLand=-1;}
      deepSystemCam.speed=std::clamp(deepSystemCam.speed*std::exp(wheel*.25),1e-14,deepSystemLimit*2.);
      if(!deepSystemFlight.active){
       Vec old=deepSystemCam.position;
       deepSystemCam.move(f,r,u,dt*prefs.movement,IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));
       // Guard the primary and selected solid body against a manual crossing.
       for(int id:{0,deepBody}){
        Vec center=deepBodyCenter(id);double rad=deepBodyRadius(id)*1.01;
        if(rad>0&&(old-center).length()>rad){
         if(auto hit=approachFraction(old-center,deepSystemCam.position-center,rad))
          deepSystemCam.position=old+(deepSystemCam.position-old)*std::max(0.,*hit-1e-8);
        }
       }
      }else deepSystemFlight.advance(deepSystemCam,dt);
      acquireDeepPlanet();
      }
      syncDeepSystem();
      if(deepSystemCam.position.length()>deepSystemLimit*1.5)exitDeepSystem(false);
     }else if(deep){
      if(IsKeyPressed(KEY_M)||IsKeyPressed(KEY_N)){
       if(IsKeyPressed(KEY_M))deepKind=DeepKind((int(deepKind)+1)%5);else ++modelSeed;
       deepRenderer.configure("",{});deepTarget.reset();deepFlight.cancel();deepFrame.reset();deepGalaxyId.clear();modelLabel="Generic synthetic model";
      }
      if(deepKind<DeepKind::cluster){
       if(deepStars&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){
        auto p=GetMousePosition();double x=p.x/uiZoom,y=p.y/uiZoom;
        bool inScene=!hud||((x>370||y>365)&&(x<uw-160||y>42+15*29)&&
          (notice.empty()||x>370||y<375||y>417));
        if(inScene){
         if(auto hit=deepRenderer.pick(deepCamera,p.x,p.y,w,h)){
          deepFlight.cancel();deepTarget=*hit;deepRenderer.pinTarget(hit);notice.clear();
         }else notice="No star under cursor; click a visible point or press F for nearest";
        }
       }
       if(IsKeyPressed(KEY_F))approachDeepStar();
      }
      if(IsKeyPressed(KEY_T))prefs.dust=deepDust=!deepDust;
      if(IsKeyPressed(KEY_C))prefs.modelStars=deepStars=!deepStars;
      if(IsKeyPressed(KEY_X))modelCount=modelCount==8192?32768:modelCount==32768?65536:8192;
      if(IsKeyPressed(KEY_O)){deepFlight.cancel();deepTarget.reset();deepRenderer.pinTarget(std::nullopt);deepCamera.position=deepRenderer.photographed()?Vec{0,2.4,.01}:Vec{.4,1.3,2.4};deepCamera.lookAt({});deepCamera.speed=.6;}
      if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))deepCamera.turn(delta.x,delta.y);
      deepCamera.speed=std::clamp(deepCamera.speed*std::exp(wheel*.25),1e-16,4.);
      if(wheel||IsMouseButtonDown(MOUSE_BUTTON_RIGHT)||IsKeyDown(KEY_W)||IsKeyDown(KEY_S)||IsKeyDown(KEY_A)||IsKeyDown(KEY_D)||IsKeyDown(KEY_Q)||IsKeyDown(KEY_E))deepFlight.cancel();
      Vec previousDeepPosition=deepCamera.position;
      deepCamera.move(int(IsKeyDown(KEY_W))-int(IsKeyDown(KEY_S)),int(IsKeyDown(KEY_D))-int(IsKeyDown(KEY_A)),int(IsKeyDown(KEY_E))-int(IsKeyDown(KEY_Q)),dt*prefs.movement,IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));
      const bool guided=deepFlight.active;
      deepFlight.advance(deepCamera,dt);
      if(!guided&&prefs.proceduralUniverse&&deepKind<DeepKind::cluster){
       if(auto arrival=deepRenderer.systemEntry(previousDeepPosition,deepCamera.position)){
        deepTarget=arrival->first;deepRenderer.pinTarget(deepTarget);
        // Keep the entry just inside the sphere in local physical units,
        // preserving the approach direction and preventing a fast crossing.
        Vec hit=previousDeepPosition+(deepCamera.position-previousDeepPosition)*arrival->second;
        Vec radial=(hit*deepRenderer.radiusPc()-deepTarget->position).unit();
        if(radial.length()==0)radial=deepCamera.forward()*-1.;
        if((hit*deepRenderer.radiusPc()-deepTarget->position).length()>galaxySystemEntryPc*.9999)
         hit=(deepTarget->position+radial*(galaxySystemEntryPc*.9999))/deepRenderer.radiusPc();
        deepCamera.position=hit;
        deepCamera.speed=std::min(deepCamera.speed,galaxySystemEntryPc/deepRenderer.radiusPc()*.2);
       }
      }
      acquireDeepSystem();
      if(deepFrame&&leaveGalaxyDistance(deepCamera.position))leaveDeep(false);
      else if(deepCamera.position.length()>20)deepCamera.position=deepCamera.position.unit()*20.;
     }else if(terrain){
      if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))surface.turn(delta.x,delta.y);
      surface.turn((int(IsKeyDown(KEY_RIGHT))-int(IsKeyDown(KEY_LEFT)))*dt*180,(int(IsKeyDown(KEY_DOWN))-int(IsKeyDown(KEY_UP)))*dt*180);
      surface.roll=std::remainder(surface.roll+(int(IsKeyDown(KEY_K))-int(IsKeyDown(KEY_J)))*dt*.7,2*pi);
      surface.zoom(wheel);
      if(IsKeyPressed(KEY_N)&&!effects.exoplanet){++surface.seed;surface.clampGround();}
      if(beganTerrain&&IsKeyPressed(KEY_P)){surface.descending=true;surface.roll=0;}
      if(IsKeyPressed(KEY_T))prefs.atmosphere=effects.atmosphere=!effects.atmosphere;
      if(IsKeyPressed(KEY_C))prefs.clouds=effects.clouds=!effects.clouds;
      if(IsKeyPressed(KEY_V)&&linkedBody==0&&atmospherePreset(effects.profile).ocean){prefs.ocean=surface.ocean=!surface.ocean;surface.clampGround();}
      if(!effects.exoplanet)effects.sunAngle=std::remainder(effects.sunAngle+(int(IsKeyDown(KEY_K))-int(IsKeyDown(KEY_J)))*dt*.6,2*pi);
      effects.clock=std::fmod(effects.clock+dt*.015,4096.);
      if(IsKeyPressed(KEY_O)){surface.reset(surface.radiusM,surface.seed);if(autoLinked)leaveTerrain();}
      surface.move(int(IsKeyDown(KEY_W))-int(IsKeyDown(KEY_S)),int(IsKeyDown(KEY_D))-int(IsKeyDown(KEY_A)),int(IsKeyDown(KEY_E))-int(IsKeyDown(KEY_Q)),dt*prefs.movement,IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));surface.update(dt);
     }
     else{
      const int f=int(IsKeyDown(KEY_W))-int(IsKeyDown(KEY_S)),r=int(IsKeyDown(KEY_D))-int(IsKeyDown(KEY_A)),u=int(IsKeyDown(KEY_E))-int(IsKeyDown(KEY_Q));
      if(f||r||u||wheel||IsMouseButtonDown(MOUSE_BUTTON_RIGHT)){flight.cancel();pendingExo=-1;pendingGalaxyAddress.reset();radialFlight=0;radialTarget=-1;}
      if(f||r||u||IsMouseButtonDown(MOUSE_BUTTON_RIGHT))orbitZoom=false;
      
      if(navExo>=0){
       if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))localExo.turn(delta.x,delta.y);
       const auto& anchor=objects[std::size_t(navExo)];const double rad=anchor.kind==Kind::exoplanet?exoplanetSurface(anchor).radiusM/metresPerPc:std::max(1.,anchor.radiusKm)/(auKm*pcAu);
       localExo.speed=std::clamp(localExo.speed*std::exp(wheel*.25),.1/metresPerPc,1e11);
       if(anchor.kind==Kind::exoplanet&&exoplanetSurface(anchor).solid()&&resolvedPlanet(localExo.position.length(),rad)){
        auto model=localPlanetView(navExo);auto orbit=exoOrbit(navExo);double altitude=planetView.altitude();
        double maximum=planetFlightSpeed(altitude)/metresPerPc;
        localExo.speed=std::clamp(localExo.speed,.1/metresPerPc,maximum);
        // Keep the manual free-flight view; vertical input follows the local
        // radial direction, not the camera's tilted up vector.
        Vec from=exoBodyVector(orbit,jd,localExo.position)*metresPerPc;
        Vec dir=localExo.forward()*f+localExo.right()*r+localExo.position.unit()*u;
        Vec to=from+exoBodyVector(orbit,jd,dir.unit())*(localExo.speed*metresPerPc*std::clamp(double(dt*prefs.movement),0.,.1)*(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?5.:1.));
        auto ground=[&](Vec d){double bed=model.height(d);return model.radiusM+bed+(prefs.ocean?model.waterDepth(d,bed):0.);};
        localExo.position=exoWorldVector(orbit,jd,constrainPlanetFlight(from,to,model.radiusM,ground)/metresPerPc);
       }else{if(localExo.position.length()<20*rad)localExo.speed=std::min(localExo.speed,std::max(.1/metresPerPc,(localExo.position.length()-rad)*.8));localExo.move(f,r,u,dt*prefs.movement,IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));}
       syncExo();
      }else{
      if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))cam.turn(delta.x,delta.y);
      int nearby=solarDetail(cam.position)?nearestSolar():0;
      bool selectedMinor=selected>=0&&selected<offset&&isMinor(objects[std::size_t(selected)].kind);
      cam.speed=std::clamp(cam.speed*std::exp(wheel*.25),(nearby||selectedMinor)?.1/metresPerPc:1e-10,1e11);
      if(nearby){prepareSolarView(nearby);cam.speed=std::clamp(cam.speed,.1/metresPerPc,planetFlightSpeed(solarView.altitude())/metresPerPc);}
      if(selected>=0&&selected<offset){const auto& o=objects[std::size_t(selected)];double rad=o.kind==Kind::star?estimatedRadiusPc(o):o.kind==Kind::exoplanet&&o.orbitAu>0?exoplanetSurface(o).radiusM/metresPerPc:0.;
       if(selectedMinor&&std::size_t(selected)>=minorStart&&std::size_t(selected)-minorStart<minorBounds.size())rad=o.radiusKm*1000/metresPerPc*minorBounds[std::size_t(selected)-minorStart];
       double dist=(cam.position-(o.kind==Kind::exoplanet&&o.orbitAu>0?exoCenter(selected,jd):o.position)).length();if(rad>0&&dist<20*rad)cam.speed=std::min(cam.speed,std::max(selectedMinor?.1/metresPerPc:1e-10,(dist-rad)*.8));}
      if(nearby){Vec direction=cam.forward()*f+cam.right()*r+(cam.position-bodyCenter(nearby)).unit()*u;cam.position=cam.position+direction.unit()*cam.speed*std::clamp(double(dt*prefs.movement),0.,.1)*(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?5.:1.);}
      else cam.move(f,r,u,dt*prefs.movement,IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));
      }
      auto mouse=GetMousePosition();bool inScene=!hud||((mouse.x/uiZoom>370||mouse.y/uiZoom>(inspectorVisible&&inspector.expanded?150:365))&&(mouse.x/uiZoom<uw-160||mouse.y/uiZoom>42+15*29)&&!inspectorHover&&((notice.empty())||mouse.x/uiZoom>370||mouse.y/uiZoom<(inspectorVisible&&inspector.expanded?145:375)||mouse.y/uiZoom>(inspectorVisible&&inspector.expanded?187:417)));
      if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT))sceneDrag.press(inScene);
      bool drag=IsMouseButtonDown(MOUSE_BUTTON_LEFT)&&sceneDrag.move(delta.x,delta.y);
      if(drag|| (orbitZoom&&wheel)){
       if(auto pivot=selectedPivot()){
        flight.cancel();pendingExo=-1;pendingGalaxyAddress.reset();localFlightActive=false;
        auto& c=navExo>=0?localExo:cam;
        // Never rotate around a distant unresolvable point in atlas coordinates.
        if(pivot->second>0&&(c.position-pivot->first).length()<pivot->second*10000){
         double minimum=pivot->second*1.32;
         if(selected>=offset&&isLandable(selected-offset))minimum=pivot->second*.994;
         if(navExo>=0&&selected==navExo&&objects[std::size_t(navExo)].kind==Kind::exoplanet&&exoplanetSurface(objects[std::size_t(navExo)]).solid())minimum=pivot->second*.994;
         orbitCamera(c,pivot->first,drag?delta.x:0.,drag?delta.y:0.,orbitZoom?wheel:0.,minimum);radialFlight=0;radialTarget=-1;syncExo();orbitZoom=true;
        }else if(drag)c.turn(delta.x,delta.y);
       }else if(drag){auto& c=navExo>=0?localExo:cam;c.turn(delta.x,delta.y);syncExo();}
      }
      auto& angleCam=navExo>=0?localExo:cam;
      angleCam.turn((int(IsKeyDown(KEY_RIGHT))-int(IsKeyDown(KEY_LEFT)))*dt*180,(int(IsKeyDown(KEY_DOWN))-int(IsKeyDown(KEY_UP)))*dt*180);
      angleCam.roll=std::remainder(angleCam.roll+(int(IsKeyDown(KEY_K))-int(IsKeyDown(KEY_J)))*dt*.7,2*pi);syncExo();
      if(IsMouseButtonReleased(MOUSE_BUTTON_LEFT)&&sceneDrag.release()&&inScene){auto hit=renderer.pick(mouse.x,mouse.y);if(hit){selected=int(*hit);pendingGalaxyAddress.reset();orbitZoom=false;}}

     }
    }
    // Transport the nearby observer with the orbit when simulation time advances.
    // Close to the ground also preserve the body-fixed position and view.
    int carriedSolar=0;Vec oldSolarCenter{};
    if(!terrain&&!deep&&!black&&!flight.active&&navExo<0&&solarDetail(cam.position)){carriedSolar=nearestSolar();if(carriedSolar)oldSolarCenter=bodyCenter(carriedSolar);}
    jd=std::clamp(jd+rate*dt,minJD,maxJD);
    if(deep&&!evolution&&deepPlanetId>=0)syncDeepSystem();
    if(jd!=previousJD&&carriedSolar){
     Vec relative=cam.position-oldSolarCenter,oldPrevious=previousPosition-oldSolarCenter;double radius=solarBodyRadius(carriedSolar)*1000/metresPerPc;
     if(relative.length()<radius*1.01){
      Vec f=bodyToWorld(worldToBody(cam.forward(),carriedSolar,previousJD),carriedSolar,jd),up=bodyToWorld(worldToBody(cam.up(),carriedSolar,previousJD),carriedSolar,jd);
      relative=bodyToWorld(worldToBody(relative,carriedSolar,previousJD),carriedSolar,jd);oldPrevious=bodyToWorld(worldToBody(oldPrevious,carriedSolar,previousJD),carriedSolar,jd);
      cam.lookAt(cam.position+f);cam.alignUp(up);
     }
     cam.position=bodyCenter(carriedSolar)+relative;previousPosition=bodyCenter(carriedSolar)+oldPrevious;
    }
    if(jd!=previousJD&&!terrain&&!deep&&!black&&!flight.active&&navExo>=0&&objects[std::size_t(navExo)].kind==Kind::exoplanet){
     auto orbit=exoOrbit(navExo);auto model=exoplanetSurface(orbit);
     if(model.solid()&&localExo.position.length()*metresPerPc<model.radiusM*1.01){
      Vec f=exoWorldVector(orbit,jd,exoBodyVector(orbit,previousJD,localExo.forward())),up=exoWorldVector(orbit,jd,exoBodyVector(orbit,previousJD,localExo.up()));
      localExo.position=exoWorldVector(orbit,jd,exoBodyVector(orbit,previousJD,localExo.position));previousLocal=exoWorldVector(orbit,jd,exoBodyVector(orbit,previousJD,previousLocal));localExo.lookAt(localExo.position+f);localExo.alignUp(up);
     }
    }
    if(!terrain&&!deep&&!black){
     const bool flying=flight.active;
     if(localFlightActive&&navExo>=0){flight.advance(localExo,dt);if(!flight.active)localFlightActive=false;}else{localFlightActive=false;flight.advance(cam,dt);}
     if(flying&&!flight.active&&pendingExo>=0){
      navExo=pendingExo;localExo=cam;
      const auto orbit=exoOrbit(navExo);Vec shift=exoplanetOffsetAt(orbit,jd);
      localExo.position=pendingInspect?pendingOffset:pendingOffset-shift;
      localExo.lookAt(pendingInspect?Vec{}:shift*-1.);localExo.speed=std::max(.1/metresPerPc,pendingOffset.length()*.18);activeHost=orbit.hostName;pendingExo=-1;
     }
     
     // Acquire a local frame before entering the overlap, including manual approaches.
     if(navExo<0&&!flight.active&&selected>=0&&selected<offset){
      const auto& o=objects[std::size_t(selected)];
      if(o.kind==Kind::exoplanet&&o.orbitAu>0){
       const auto model=exoplanetSurface(o);Vec relative=cam.position-exoCenter(selected,jd);
       if(relative.length()>0&&resolvedPlanet(relative.length()*metresPerPc,model.radiusM)){
        navExo=selected;localExo=cam;localExo.position=relative;
       }
      }
     }
     syncExo();
    }
    // Qualified navigation is staged through the global atlas. Copy the
    // address before entering: acquiring the new frame clears pending state.
    if(!terrain&&!deep&&!black&&!flight.active&&pendingGalaxyAddress){
     auto address=*pendingGalaxyAddress;pendingGalaxyAddress.reset();
     if(selected>=0&&std::size_t(selected)<staticCount&&objects[std::size_t(selected)].id==address.galaxy&&prefs.proceduralUniverse){
      const auto& galaxy=objects[std::size_t(selected)];
      if(enterGalaxyDistance(galaxyFrame(galaxy,galaxyProfile(galaxy).radiusPc),cam.position))openGalaxyAddress(address);
      else notice="Galaxy approach cancelled";
     }
    }
    // Free flight can enter an external galaxy without selecting it first.
    // The local Solar System and explicit star/planet navigation retain their
    // existing modes; Milky Way entry remains an explicit selection.
    if(!smoke&&!inputTest&&!searching&&!terrain&&!deep&&!black&&!flight.active&&navExo<0&&activeHost.empty()&&prefs.proceduralUniverse){
     bool galaxySelected=selected>=0&&std::size_t(selected)<staticCount&&objects[std::size_t(selected)].kind==Kind::galaxy;
     if(galaxySelected){
      const auto& galaxy=objects[std::size_t(selected)];
      if(enterGalaxyDistance(galaxyFrame(galaxy,galaxyProfile(galaxy).radiusPc),cam.position))enterDeep(true);
     }
     if(!deep&&(selected<0||galaxySelected)){
      if(auto index=galaxyGateway.nearest(cam.position)){selected=int(*index);filter=0;enterDeep(true);}
     }
    }
    // Synchronise the coarse atlas position even while the local frame owns
    // flight. Presets and settings can then use the real galactic location.
    if(deep&&!evolution&&deepFrame)cam=deepFrame->leave(deepCamera);
    // Allow flight through the corona, but stop manual motion before the opaque
    // surface of the Sun or the selected resolved star, including fast crossings.
    if(!smoke&&!terrain&&!deep&&!black&&!flight.active&&navExo<0){
     Vec center{};double radius=solarRadiusKm/(auKm*pcAu);
     if(selected>=0&&selected<offset){
      const auto& target=objects[std::size_t(selected)];
      if(target.kind==Kind::star){center=target.position;radius=estimatedRadiusPc(target);}
     }
     double guard=radius*1.001;
     Vec from=previousPosition-center,to=cam.position-center;
     if(guard>0.)cam.position=center+guardOpaqueApproach(from,to,guard);
    }
    // Orbits are updated from their own JPL epoch, never static stellar coordinates.
    static double minorJD=-1;
    if(minorJD!=jd){for(std::size_t i=0;i<minor.size();++i){auto& o=objects[minorStart+i];o.position=minorPosition(minor[i],jd);o.distancePc=o.position.length();}minorJD=jd;}
    if(!smoke&&!terrain&&!deep&&!black&&!flight.active&&navExo<0&&(solarDetail(cam.position)||solarDetail(previousPosition))){
     // Gas giants and minor bodies do not have a landable terrain renderer.
     // Prevent the camera from entering their opaque model or crossing it in
     // a fast step. This also repairs saved cameras already inside a model.
     auto stopOutside=[&](Vec center,double radius){
      if(!(radius>0.))return;
      Vec from=previousPosition-center,to=cam.position-center;
      // Cheap segment proximity test before the swept sphere intersection.
      Vec step=to-from;double len2=step.dot(step);
      double t=len2>0.?std::clamp(-from.dot(step)/len2,0.,1.):0.;
      if((from+step*t).length()<=radius)cam.position=center+guardOpaqueApproach(from,to,radius);
     };
     for(int id=5;id<=8;++id)stopOutside(bodyCenter(id),solarBodyRadius(id)*1000/metresPerPc*1.001);
     for(std::size_t i=0;i<minor.size();++i){const auto& o=objects[minorStart+i];stopOutside(o.position,o.radiusKm*1000/metresPerPc*minorBounds[i]*1.001);}
    }
    if(!smoke&&!terrain&&!deep&&!black&&!flight.active&&navExo<0&&(solarDetail(cam.position)||solarDetail(previousPosition))){
     int id=nearestSolar();
     if(!id){double first=2.;for(int j=1;j<=lastSolarBody;++j)if(isLandable(j)){
       double rad=solarBodyRadius(j)*1000/metresPerPc;auto hit=approachFraction(previousPosition-bodyCenter(j),cam.position-bodyCenter(j),rad*1.006);
       if(hit&&*hit<first){id=j;first=*hit;}
      }}
     if(id){prepareSolarView(id);Vec center=bodyCenter(id);double radius=solarView.radiusM;
      Vec from=worldToBody(previousPosition-center,id,jd)*metresPerPc,to=worldToBody(cam.position-center,id,jd)*metresPerPc;
      auto ground=[&](Vec dir){SurfaceCamera sample=solarView;sample.position=dir*radius;return sample.groundRadius();};
      to=constrainPlanetFlight(from,to,radius,ground);
      if(radialFlight&&radialTarget==offset+id){
       Vec direction=to.unit();double targetRadius=radialFlight<0?ground(direction)+2.:3*radius;
       double next=radialFlightStep(to.length(),targetRadius,dt);to=direction*next;
       if(next==targetRadius){if(radialFlight<0){Vec up=bodyToWorld(direction,id,jd).unit();Vec tangent=cam.forward()-up*cam.forward().dot(up);if(tangent.length()<1e-5)tangent=cam.right();cam.lookAt(cam.position+tangent.unit());cam.alignUp(up);cam.speed=1.7/metresPerPc;}else cam.speed=radius*.1/metresPerPc;radialFlight=0;radialTarget=-1;}
      }
      cam.position=center+bodyToWorld(to/metresPerPc,id,jd);
     }
    }
    if(!smoke&&!beganTerrain&&!terrain&&!deep&&!black&&!searching&&!flight.active&&selected>=0&&selected<offset){
     const auto& o=objects[std::size_t(selected)];
     if(o.kind==Kind::exoplanet&&o.orbitAu>0&&(navExo<0||exoOrbit(navExo).hostName==o.hostName)){
      const auto model=exoplanetSurface(o);
      const Vec center=exoCenter(selected,jd);
      bool sameHost=navExo>=0&&exoOrbit(navExo).hostName==o.hostName;
      const Vec to=sameHost?exoHostCamera(localExo,exoplanetOffsetAt(exoOrbit(navExo),jd)).position-exoplanetOffsetAt(exoOrbit(selected),jd):cam.position-center;
      const Vec from=sameHost?(previousNav==navExo?previousLocal+exoplanetOffsetAt(exoOrbit(navExo),previousJD)-exoplanetOffsetAt(exoOrbit(selected),previousJD):to):previousPosition-exoCenter(selected,previousJD);
      if(model.solid()){
       // Rebase before the body is resolved, without changing the view or
       // truncating the motion at the old atmosphere entry radius.
       if(navExo!=selected&&resolvedPlanet(to.length()*metresPerPc,model.radiusM)&&(navExo<0||to.length()<localExo.position.length()*.5)){
        auto old=navExo>=0?localExo:cam;navExo=selected;localExo=old;localExo.position=to;syncExo();
       }
      }else if(auto fraction=approachFraction(from,to,model.radiusM/metresPerPc*1.06);fraction&&from.length()>model.radiusM/metresPerPc*1.06)
       {Vec guarded=from+(to-from)*std::max(0.,*fraction-1e-8);if(sameHost){navExo=selected;localExo.position=guarded;syncExo();}else cam.position=center+guarded;}
     }
    }
    if(!terrain&&!deep&&!black&&!flight.active&&navExo>=0&&objects[std::size_t(navExo)].kind==Kind::exoplanet){
     auto orbit=exoOrbit(navExo);auto model=exoplanetSurface(orbit);
     if(model.solid()&&resolvedPlanet(localExo.position.length()*metresPerPc,model.radiusM)){
      localPlanetView(navExo);Vec body=exoBodyVector(orbit,jd,localExo.position)*metresPerPc;
      auto ground=[&](Vec d){double bed=model.height(d);return model.radiusM+bed+(prefs.ocean?model.waterDepth(d,bed):0.);};
      Vec previous=previousNav==navExo?exoBodyVector(orbit,jd,previousLocal)*metresPerPc:body;
      body=constrainPlanetFlight(previous,body,model.radiusM,ground);
      if(radialFlight&&radialTarget==navExo){
       Vec direction=body.unit();double targetRadius=radialFlight<0?ground(direction)+2.:3*model.radiusM;
       double next=radialFlightStep(body.length(),targetRadius,dt);body=direction*next;
       if(next==targetRadius){if(radialFlight<0){Vec up=exoWorldVector(orbit,jd,direction);Vec tangent=localExo.forward()-up*localExo.forward().dot(up);if(tangent.length()<1e-5)tangent=localExo.right();localExo.lookAt(localExo.position+tangent.unit());localExo.alignUp(up);localExo.speed=1.7/metresPerPc;}else localExo.speed=model.radiusM*.1/metresPerPc;radialFlight=0;radialTarget=-1;}
      }
      localExo.position=exoWorldVector(orbit,jd,body/metresPerPc);syncExo();
     }
    }
    if(!terrain&&!deep&&!black&&!flight.active&&navExo>=0){
     auto orbit=exoOrbit(navExo);auto sys=exoplanetSystems.find(orbit.hostName);
     double limit=sys==exoplanetSystems.end()?1e-5:systemRadiusPc(objects,sys->second);
     if(!retainSystem(exoHostCamera(localExo,exoplanetOffsetAt(orbit,jd)).position,limit,true)){syncExo();navExo=-1;}
    }
    if(terrain&&linkedBody>0){
     effects.actualSun=spinVector(worldToBody(bodyCenter(linkedBody)*-1,linkedBody,jd).unit(),(effects.sunAngle-.7)/(2*pi));
     if(beganTerrain&&autoLinked&&surface.position.length()>=surface.radiusM*terrainExitRatio)leaveTerrain();
    }

    if(!terrain&&!deep&&!black){
     if(!prefs.proceduralUniverse){
      if(navExo>=0&&isProcedural(objects[std::size_t(navExo)])){syncExo();navExo=-1;activeHost.clear();}
      if(pendingExo>=0&&isProcedural(objects[std::size_t(pendingExo)])){pendingExo=-1;flight.cancel();}
     }
     if(navExo>=0)activeHost=exoOrbit(navExo).hostName;
     else if(!flight.active){
      auto old=exoplanetSystems.find(activeHost);
      if(old==exoplanetSystems.end()||old->second.empty()||!retainSystem(cam.position-objects[old->second.front()].position,systemRadiusPc(objects,old->second),true))activeHost.clear();
      if(activeHost.empty()){
       double best=1.;
       for(const auto& [name,ids]:exoplanetSystems){
        if(ids.empty()||(!prefs.proceduralUniverse&&isProcedural(objects[ids.front()])))continue;
        const double radius=systemRadiusPc(objects,ids),score=(cam.position-objects[ids.front()].position).length()/radius;
        if(score<best){best=score;activeHost=name;}
       }
      }
     }else activeHost.clear();
     updateSectors();
    }
    const bool solar=!terrain&&!deep&&!black&&solarDetail(cam.position)&&(filter==0||filter==1);
    bool traced=false;
    if(!solar||!prefs.pathTracing)pathRenderer.invalidate();
    BeginDrawing();ClearBackground(Color{3,6,14,255});
    if(prefs.starAnimation)stellarClock+=std::min(.1,double(dt))*prefs.starAnimationRate;
    int nearbySolar=!smoke&&solar?nearestSolar():0;
    int resolvedSolar=nearbySolar&&solarTerrainVisible((cam.position-bodyCenter(nearbySolar)).length()*metresPerPc,solarBodyRadius(nearbySolar)*1000.)?nearbySolar:0;
    // At close orbital scale prefer the full-resolution photographic globe
    // over the path tracer's compact planetary atlas.
    bool closeMappedSolar=nearbySolar&&(cam.position-bodyCenter(nearbySolar)).length()*metresPerPc<8.*solarBodyRadius(nearbySolar)*1000.;
    int resolvedExo=-1;
    if(!terrain&&!deep&&!black&&navExo>=0&&objects[std::size_t(navExo)].kind==Kind::exoplanet){auto model=exoplanetSurface(objects[std::size_t(navExo)]);if(model.solid()&&resolvedPlanet(localExo.position.length()*metresPerPc,model.radiusM))resolvedExo=navExo;}
    auto drawTerrainFrame=[&](const SurfaceCamera& view,PlanetEffects renderEffects,double alpha,bool preview){
     renderEffects.exposure=prefs.exposure;renderEffects.bloom=prefs.bloom;renderEffects.materialDetail=prefs.materialDetail;
     renderEffects.surfaceScatter=prefs.materialDetail&&!safeLaunch;renderEffects.scatterQuality=quality;
     renderEffects.waveTime=std::fmod(GetTime(),10*pi);
     if(renderEffects.exoplanet){if(!renderEffects.exoplanet->hasAtmosphere()){renderEffects.atmosphere=false;renderEffects.clouds=false;}renderEffects.climate=exoClimate(*renderEffects.exoplanet,jd);renderEffects.localWeather=sampleClimate(renderEffects.climate,view.radial(),view.groundRadius()-view.radiusM);}
     renderEffects.compatibility=prefs.compatibility;renderEffects.gpuTerrain=prefs.gpuTerrain&&!safeLaunch;renderEffects.virtualTextures=prefs.virtualTextures&&!safeLaunch;renderEffects.textureCacheMiB=prefs.textureCacheMiB;
     renderEffects.pathTracing=prefs.pathTracing&&!safeLaunch;renderEffects.pathBounces=prefs.pathBounces;renderEffects.pathScale=std::min(prefs.pathScale,quality==0?.50:quality==1?.75:1.);renderEffects.pathReflected=prefs.reflectedLight;

     // Keep the overlap rasterized; path tracing starts below the overlap.
     if(preview||(renderEffects.exoplanet&&view.position.length()/view.radiusM>1.16))renderEffects.pathTracing=false;
     int tw=std::min(w,quality==2?3000:quality==1?1920:1280),th=std::max(1,int(std::lround(double(tw)*h/std::max(1,w))));
     const bool hdr=!renderEffects.pathTracing&&!prefs.compatibility&&prefs.hdr&&planetHdr.begin(tw,th);
     const bool ldr=!hdr&&(alpha<1.||preview)&&transitionTarget.begin(tw,th);
     if(!hdr&&!ldr&&(alpha<1.||preview))return false;
     renderEffects.hdr=hdr;
     if(hdr){
      if(lastTemporalFrame!=frames-1||preview)planetHdr.invalidateTemporal();
      TemporalKey key;key.position=view.position;key.forward=view.forward();key.up=view.viewUp();key.sun=renderEffects.actualSun;
      key.radius=view.radiusM;key.jd=jd;key.identity=std::uint64_t(view.seed)^(std::uint64_t(renderEffects.profile)<<32);
      key.flags=std::uint64_t(quality)|(std::uint64_t(renderEffects.clouds)<<3)|(std::uint64_t(renderEffects.atmosphere)<<4)|(std::uint64_t(view.ocean)<<5)|(std::uint64_t(renderEffects.materialDetail)<<6)|(std::uint64_t(renderEffects.gpuTerrain)<<7)|(std::uint64_t(renderEffects.virtualTextures)<<8)|(std::uint64_t(renderEffects.textureCacheMiB)<<9)|(std::uint64_t(renderEffects.nightInspection)<<25);
      auto jitter=planetHdr.temporal(key,!preview&&alpha>=.999&&rate==0&&quality>0,prefs.temporalAA&&!preview&&!safeLaunch);
      renderEffects.jitterX=jitter[0];renderEffects.jitterY=jitter[1];lastTemporalFrame=frames;
     }else planetHdr.invalidateTemporal();
     bool ok=true;
     try{renderer.terrain(view,prefs.compatibility&&!renderEffects.pathTracing&&!renderEffects.gpuTerrain?std::min<std::size_t>(patchBudget,48):patchBudget,renderEffects);}
     catch(const std::exception& e){TraceLog(LOG_WARNING,"Planet render exception: %s",e.what());ok=false;}
     if(hdr)planetHdr.end(prefs.exposure,prefs.bloom,1.5,ok?alpha:0.);
     if(ldr)transitionTarget.end(ok?alpha:0.);
     // Screen-space particles are intentionally excluded from temporal history.
     if(ok&&!preview&&!safeLaunch&&!renderEffects.pathTracing)drawPrecipitation(view,renderEffects,GetTime());
     return ok;
    };
    if(black)blackRenderer.draw(blackView);
    else if(deep&&evolution){if(!deepRenderer.drawEvolution(evolutionMass,evolutionAge,evolutionTime,quality,evolutionZoom,evolutionMagnetic))ua::drawUiText("Evolution shader unavailable",20,h/2,20,ORANGE);}
    else if(deep){
     StarGpu::forceCompatibility(safeLaunch||safeStars||prefs.compatibilityStars);
     if(deepFrame&&deepRenderer.hasCatalog()&&gaiaArchive.available()&&gaiaPage.empty()&&!smoke&&!inputTest){
      // A spherical working set is independent of look direction, avoiding
      // changes in the synthetic exclusion mask when the camera rotates.
      gaiaArchive.update(deepFrame->leave(deepCamera),w,h,16384,2000.0+(jd-j2000)/365.25,250.);
      deepRenderer.updateArchive(*deepFrame,gaiaArchive.objects(),gaiaArchive.page());
     }
     // Keep the surrounding atlas sky visible on both sides of the external
     // galaxy boundary, but omit the active galaxy to avoid double emission.
     if(deepFrame&&!deepGalaxyId.empty()&&deepGalaxyId!="Milky Way"){
      renderer.stellarPhotography(prefs.exposure,prefs.bloom,prefs.hdr&&!safeLaunch,0.,false,prefs.autoExposure);
      renderer.catalog(objects,spatial,cam,Mode::universe,gaia,0,-1,w,h,budget,false,nullptr,nullptr,-1,nullptr,prefs.proceduralUniverse?&proceduralSpatial:nullptr,nullptr,nullptr,deepGalaxyId);
      renderer.clearHits();
     }
     deepRenderer.stellarSurface(stellarClock,prefs.starSurfaceDetail,prefs.starCorona,prefs.starActivity,quality);
     deepRenderer.draw(deepCamera,deepKind,modelSeed,modelCount,raySteps,deepDust,deepStars,deepSystem.empty()?std::string_view{}:std::string_view(deepSystem.front().id),deepFrame&&!deepGalaxyId.empty()&&deepGalaxyId!="Milky Way");
     if(!deepSystem.empty()){
      renderer.clearHits();
      renderer.stellarSurface(stellarClock,prefs.starSurfaceDetail,prefs.starCorona,prefs.starActivity,quality);
      renderer.stellarPhotography(prefs.exposure,prefs.bloom,false,0.,false,prefs.autoExposure);
      renderer.virtualPlanetColor(prefs.virtualTextures&&!safeLaunch,prefs.textureCacheMiB);
      int resolvedDeep=-1;
      if(deepPlanetId>=0&&deepPlanetModel&&resolvedPlanet(deepPlanetCam.position.length(),deepPlanetModel->radiusM))resolvedDeep=deepPlanetId;
      renderer.exoplanetSystem(deepSystem,deepSystemIds,deepSystemCam,jd,deepBody,w,h,prefs.atmosphere,prefs.clouds,quality,&deepSystemCam,resolvedDeep);
      if(resolvedDeep>=0){
       const auto& model=*deepPlanetModel;const auto& orbit=deepSystem[std::size_t(resolvedDeep)];
       deepPlanetView.ocean=prefs.ocean&&model.ocean();deepPlanetView.renderForward.reset();deepPlanetView.renderUp.reset();
       enterExoFrame(deepPlanetView,deepPlanetCam.position/metresPerPc,deepPlanetCam.forward(),deepPlanetCam.up());
       deepPlanetView.renderForward=deepPlanetCam.forward();deepPlanetView.renderUp=deepPlanetCam.up();
       PlanetEffects view;view.exoplanet=model;view.profile=model.atmosphereProfile();view.atmosphere=prefs.atmosphere&&model.hasAtmosphere();view.clouds=prefs.clouds&&view.atmosphere;
       view.actualSun=exoBodyVector(orbit,jd,exoplanetOffsetAt(orbit,jd).unit()*-1.);view.clock=exoWeatherClock(jd);view.cloudSamples=quality==0?8:quality==1?20:40;
       auto light=systemLight(deepSystem,deepSystemIds,orbit,jd);
       view.lighting.solar=model.irradiance*light.primaryVisibility;view.lighting.gain=prefs.autoExposure?1./model.irradiance:1.;
       view.lighting.extra[0]={exoBodyVector(orbit,jd,light.secondaryDirection),Vec{1.,.92,.82}*light.secondaryFlux};
       view.compositeSky=true;view.compatibility=prefs.compatibility;view.hdr=false;view.pathTracing=false;
       view.gpuTerrain=prefs.gpuTerrain&&!safeLaunch;view.virtualTextures=prefs.virtualTextures&&!safeLaunch;view.textureCacheMiB=prefs.textureCacheMiB;
       view.scatterQuality=quality;view.materialDetail=prefs.materialDetail;view.surfaceScatter=prefs.materialDetail&&!safeLaunch;view.exposure=prefs.exposure;view.waveTime=std::fmod(GetTime(),10*pi);
       view.climate=exoClimate(model,jd);view.localWeather=sampleClimate(view.climate,deepPlanetView.radial(),deepPlanetView.groundRadius()-deepPlanetView.radiusM);
       try{renderer.terrain(deepPlanetView,patchBudget,view);if(!safeLaunch)drawPrecipitation(deepPlanetView,view,GetTime());}
       catch(const std::exception& e){TraceLog(LOG_WARNING,"Galaxy planet renderer: %s",e.what());notice="Planet rendering failed";}
      }
     }
    }
    else if(terrain){
     auto renderEffects=effects;
     if(effects.exoplanet){renderEffects.clock=exoWeatherClock(jd);renderEffects.cloudSamples=quality==0?8:quality==1?20:40;renderEffects.lighting.gain=prefs.autoExposure?1./effects.exoplanet->irradiance:1.;}
     if(linkedBody>0){renderEffects.nightInspection=prefs.nightInspection;renderEffects.lighting=solarLighting(linkedBody,jd,prefs.reflectedLight,prefs.autoExposure,emitters);for(auto& l:renderEffects.lighting.extra)l.direction=spinVector(l.direction,bodySpin(linkedBody,jd));}
     if(linkedBody==3&&prefs.starCorona){
      auto magnetic=planetMagnetosphere(3);
      renderEffects.magneticAxis=worldToBody(eclipticToWorld(magnetic.axis),3,jd).unit();
      renderEffects.auroraActivity=solarWindActivity(bodyCenter(3).length()*pcAu,stellarClock,prefs.starActivity);
      renderEffects.auroraTime=stellarClock;renderEffects.auroraSamples=8+4*quality;
     }
     if(!drawTerrainFrame(surface,renderEffects,1.,false)){
      prefs.compatibility=true;prefs.hdr=false;leaveTerrain();notice="Planet render failed. Press P to retry in safe mode.";
     }
    }
    else{
     if(gaia&&gaiaArchive.available()&&gaiaPage.empty()&&!smoke&&!inputTest)gaiaArchive.update(cam,w,h,budget,2000.0+(jd-j2000)/365.25);
     StarGpu::forceCompatibility(safeLaunch||safeStars||prefs.compatibilityStars);
     renderer.stellarSurface(stellarClock,prefs.starSurfaceDetail,prefs.starCorona,prefs.starActivity,quality);
     double contrastWeight=prefs.solarSystemContrast&&solar?solarContrastWeight(cam.position):0.;
     double starBackgroundBias=-prefs.solarBackgroundDim*contrastWeight;
     const std::vector<std::size_t>* activeSystem=nullptr;
     if(auto sys=exoplanetSystems.find(activeHost);sys!=exoplanetSystems.end()&&!sys->second.empty()&&(prefs.proceduralUniverse||!isProcedural(objects[sys->second.front()])))activeSystem=&sys->second;
     renderer.galaxyPreviewSettings(catalogPath.parent_path(),modelCount,raySteps,prefs.dust,prefs.modelStars&&prefs.proceduralUniverse);
     renderer.stellarPhotography(prefs.exposure,prefs.bloom,prefs.hdr&&!safeLaunch,starBackgroundBias,contrastWeight>.001,prefs.autoExposure);renderer.labelScale(uiZoom*prefs.fontScale);renderer.catalog(objects,spatial,cam,Mode::universe,gaia,filter,selected<offset?selected:-1,w,h,budget,solar,gaia&&gaiaPage.empty()?&gaiaArchive.objects():nullptr,gaia&&gaiaPage.empty()?&gaiaArchive.ids():nullptr,gaiaArchive.page(),activeSystem,prefs.proceduralUniverse?&proceduralSpatial:nullptr,prefs.proceduralUniverse&&streamedIndex?&*streamedIndex:nullptr,prefs.proceduralUniverse?&galaxyDetail.points:nullptr);
     renderer.virtualPlanetColor(prefs.virtualTextures&&!safeLaunch,prefs.textureCacheMiB);
     if(activeSystem){renderer.lighting(prefs.reflectedLight,prefs.autoExposure,prefs.exposure,emitters);std::optional<ua::Camera> localHost;if(navExo>=0&&exoOrbit(navExo).hostName==activeHost)localHost=exoHostCamera(localExo,exoplanetOffsetAt(exoOrbit(navExo),jd));renderer.exoplanetSystem(objects,*activeSystem,cam,jd,selected,w,h,prefs.atmosphere,prefs.clouds,quality,localHost?&*localHost:nullptr,resolvedExo);}
     renderer.atmosphere(prefs.atmosphere);renderer.clouds(prefs.clouds);renderer.lighting(prefs.reflectedLight,prefs.autoExposure,prefs.exposure,emitters);renderer.nightInspection(prefs.nightInspection);renderer.virtualPlanetColor(prefs.virtualTextures&&!safeLaunch,prefs.textureCacheMiB);
     // Distant catalog volumes and their labels are background, not HUD overlays.
     renderer.additional(objects,extraIds,cam,selected,filter,w,h,!solar);
     // Near the Sun preserve its animated photosphere, even when orbital path
     // tracing is requested. The tracing preference is unchanged.
     const double sunRadiusPc=solarRadiusKm/(auKm*pcAu);
      const bool inspectingSun=solar&&(resolvedStellarVisible(cam,{},sunRadiusPc,w,h)||(prefs.starCorona&&prefs.bloom&&cam.position.length()>sunRadiusPc&&cam.position.length()<2.4*sunRadiusPc));
     if(solar&&prefs.pathTracing&&!safeLaunch&&!inspectingSun&&!resolvedSolar&&!closeMappedSolar){
      try{traced=pathRenderer.draw(cam,jd,prefs.pathBounces,prefs.pathScale,prefs.reflectedLight,prefs.autoExposure,prefs.exposure,selected>=offset?selected-offset:-1,emitters,prefs.virtualTextures&&!safeLaunch,prefs.textureCacheMiB,prefs.atmosphere,quality,prefs.clouds,prefs.nightInspection,prefs.starCorona,stellarClock,prefs.starActivity);}catch(const std::exception& e){TraceLog(LOG_WARNING,"Path tracing exception: %s",e.what());}
      if(!traced){prefs.pathTracing=false;notice="Path tracing unavailable; raster fallback";}
     }
     if(solar)renderer.solar(cam,jd,selected>=offset?selected-offset:-1,w,h,physical,true,std::size_t(offset),traced,&objects,&extraIds,filter,selected<offset?selected:-1,resolvedSolar>0?resolvedSolar:-1);
     if(resolvedSolar){
      prepareSolarView(resolvedSolar);PlanetEffects view;view.profile=resolvedSolar;view.nightInspection=prefs.nightInspection;view.atmosphere=prefs.atmosphere;view.clouds=prefs.clouds;view.actualSun=worldToBody(bodyCenter(resolvedSolar)*-1.,resolvedSolar,jd).unit();view.clock=exoWeatherClock(jd);view.cloudSamples=quality==0?8:quality==1?20:40;
      view.lighting=solarLighting(resolvedSolar,jd,prefs.reflectedLight,prefs.autoExposure,emitters);for(auto& light:view.lighting.extra)light.direction=spinVector(light.direction,bodySpin(resolvedSolar,jd));
      view.compositeSky=true;view.compatibility=prefs.compatibility;view.hdr=false;view.pathTracing=false;view.gpuTerrain=prefs.gpuTerrain&&!safeLaunch;view.virtualTextures=prefs.virtualTextures&&!safeLaunch;view.textureCacheMiB=prefs.textureCacheMiB;view.scatterQuality=quality;view.materialDetail=prefs.materialDetail;view.exposure=prefs.exposure;view.waveTime=std::fmod(GetTime(),10*pi);
      try{renderer.terrain(solarView,patchBudget,view);}catch(const std::exception& e){
        TraceLog(LOG_WARNING,"Unified solar renderer: %s; retaining orbital globe",e.what());
        renderer.solarSurfaceFallback(resolvedSolar,bodyCenter(resolvedSolar),solarBodyRadius(resolvedSolar)*1000/metresPerPc,cam,w,h,jd);
        notice="Terrain unavailable; orbital map retained";
       }
     }
     if(resolvedExo>=0){
      const auto model=localPlanetView(resolvedExo);auto orbit=exoOrbit(resolvedExo);
      PlanetEffects view;view.exoplanet=model;view.profile=model.atmosphereProfile();view.atmosphere=prefs.atmosphere&&model.hasAtmosphere();view.clouds=prefs.clouds&&view.atmosphere;
      view.actualSun=exoBodyVector(orbit,jd,exoplanetOffsetAt(orbit,jd).unit()*-1.);view.clock=exoWeatherClock(jd);view.cloudSamples=quality==0?8:quality==1?20:40;
      view.lighting.solar=model.irradiance;view.lighting.gain=prefs.autoExposure?1./model.irradiance:1.;
      if(auto sys=exoplanetSystems.find(orbit.hostName);sys!=exoplanetSystems.end()){auto light=systemLight(objects,sys->second,orbit,jd);view.lighting.solar*=light.primaryVisibility;view.lighting.extra[0]={exoBodyVector(orbit,jd,light.secondaryDirection),Vec{1.,.92,.82}*light.secondaryFlux};}
      view.compositeSky=true;view.compatibility=prefs.compatibility;view.hdr=false;view.pathTracing=false;view.gpuTerrain=prefs.gpuTerrain&&!safeLaunch;view.virtualTextures=prefs.virtualTextures&&!safeLaunch;view.textureCacheMiB=prefs.textureCacheMiB;view.scatterQuality=quality;view.materialDetail=prefs.materialDetail;view.surfaceScatter=prefs.materialDetail&&!safeLaunch;view.exposure=prefs.exposure;view.waveTime=std::fmod(GetTime(),10*pi);
      view.climate=exoClimate(model,jd);view.localWeather=sampleClimate(view.climate,planetView.radial(),planetView.groundRadius()-planetView.radiusM);
      try{renderer.terrain(planetView,patchBudget,view);if(!safeLaunch)drawPrecipitation(planetView,view,GetTime());}
      catch(const std::exception& e){TraceLog(LOG_WARNING,"Unified planet renderer: %s",e.what());notice="Planet rendering failed";}
     }
    }
    if(smoke&&frames/smoke==43){
     static const std::vector<Object> probe=[](){std::vector<Object> a(2);for(int i=0;i<2;++i){a[i].id="optics fixture";a[i].kind=Kind::star;a[i].position={i==0?-1.5:2.,0,10};a[i].absoluteMagnitude=i==0?-2.:13.;a[i].colorIndex=i==0?.1:1.4;}return a;}();
     ua::Camera testCam;testCam.lookAt({0,0,1});ClearBackground(BLACK);bool hdr=opticsHdr.begin(w,h);
     opticsProbe.draw(probe,{0,1},testCam,w,h,false,hdr,true,0);if(hdr)opticsHdr.end(0,true,.65);
    }
    // Galaxy selection has its own local camera: draw a real screen-space
    // target indicator before switching into the scaled HUD coordinate frame.
    if(hud&&deep&&!evolution&&deepSystem.empty()&&deepTarget){
     ua::Camera physicalCamera=deepCamera;physicalCamera.position=deepCamera.position*deepRenderer.radiusPc();
     if(auto p=physicalCamera.project(deepTarget->position,w,h);p&&p->x>=0&&p->x<w&&p->y>=0&&p->y<h){
      int x=int(p->x),y=int(p->y);
      DrawCircleLines(x,y,13.f,Color{4,9,16,255});DrawCircleLines(x,y,11.f,SKYBLUE);
      DrawLine(x-17,y,x-13,y,SKYBLUE);DrawLine(x+13,y,x+17,y,SKYBLUE);
      DrawLine(x,y-17,x,y-13,SKYBLUE);DrawLine(x,y+13,x,y+17,SKYBLUE);
      ua::drawUiText(deepTarget->id.c_str(),x+18,y-8,std::max(12,int(14*uiZoom)),RAYWHITE);
     }
    }
    Camera2D uiCamera{};uiCamera.zoom=uiZoom;BeginMode2D(uiCamera);
    const bool showInspector=hud&&!deep&&!black&&selected>=0&&(selected>=offset?selected-offset<=lastSolarBody:std::size_t(selected)<objects.size());
    const bool compactHud=showInspector&&inspector.expanded;
    if(hud){
     if(compactHud){
      DrawRectangle(12,12,358,128,Color{11,20,37,235});DrawRectangle(12,12,3,128,SKYBLUE);
      uiText("UNIVERSAL ATLAS",24,22,20,RAYWHITE);
      uiText(resolvedSolar?TextFormat("Altitude %.3g m | continuous flight",solarView.altitude()):resolvedExo>=0?TextFormat("Altitude %.3g m | continuous flight",planetView.altitude()):terrain?TextFormat("Altitude %.2f m | pitch %.0f | roll %.0f",surface.altitude(),surface.pitch*180/pi,surface.roll*180/pi):TextFormat("JD %.2f | %.0f days/sec",jd,rate),24,49,13,SKYBLUE);
      uiText((terrain||resolvedSolar||resolvedExo>=0)?"WASD fly | Q/E altitude | O ascend":"LMB orbit | RMB look | Z focus",24,70,13,LIGHTGRAY);
      uiText("I inspector | H HUD | F10 settings | / search",24,91,13,LIGHTGRAY);
      uiText((terrain||resolvedSolar||resolvedExo>=0)?TextFormat("%zu patches | %zu pages | %zu props",renderer.terrainTiles(),renderer.terrainColorCache(),renderer.terrainScatterCount()):TextFormat("%zu candidates | %s",renderer.candidates(),prefs.proceduralUniverse?"mixed atlas":"observed only"),24,112,12,LIGHTGRAY);
     }else{
     DrawRectangle(12,12,358,black?316:deep?320:terrain&&effects.exoplanet?321:282,Color{11,20,37,235});uiText("UNIVERSAL ATLAS NATIVE 0.11.7",24,24,20,RAYWHITE);
     uiText(black?"Schwarzschild black hole":deep?(evolution?"Stellar evolution lab":deepName(deepKind)):terrain?surfaceName.c_str():"Unified equatorial world / parsecs",24,52,15,SKYBLUE);
     uiText("1 Solar   2 Local   3 Stars   4 Galaxies",24,78,15,LIGHTGRAY);uiText("P Land  6 Deep  7 Black hole  8 Universe  9 Evolution",24,99,15,LIGHTGRAY);
     uiText("LMB orbit | RMB look | WASD QE",24,120,14,LIGHTGRAY);uiText("Z focus | arrows angle | J/K roll",24,140,14,LIGHTGRAY);
     uiText("F10 settings | F11 fullscreen | Tab filter",24,160,14,LIGHTGRAY);
     if(black){
      auto scales=blackHoleScales(blackView.mass());
      uiText(blackView.name(),24,183,14,SKYBLUE);
      uiText(TextFormat("Horizon %.4g km | shadow %.2f deg",scales.horizon,shadowAngle(blackView.radius)*180/pi),24,204,13,LIGHTGRAY);
      uiText(TextFormat("r %.1f M | inclination %.0f deg | %dx%d",blackView.radius,blackView.inclination*180/pi,blackRenderer.width(),blackRenderer.height()),24,225,13,LIGHTGRAY);
      uiText("M mass | T lens | C disk | V shift",24,246,13,LIGHTGRAY);
      uiText("Wheel r | J/K tilt | Q/E light | L quality",24,267,13,SKYBLUE);
      uiText("B return | O reset | Space texture motion",24,305,13,SKYBLUE);
     }else if(deep&&evolution){
      auto state=stellarEvolution(evolutionMass,evolutionAge);
      uiText("ILLUSTRATIVE TRACK / not catalog data",24,183,14,SKYBLUE);
      uiText(evolutionStageName(state.stage),24,204,14,RAYWHITE);
      uiText(TextFormat("M %.0f Msun | age %.1f%% | T %.0f K",evolutionMass,100*evolutionAge,state.temperatureK),24,225,13,LIGHTGRAY);
      uiText(TextFormat("R %.3g Rsun | L %.3g Lsun",state.radiusSolar,state.luminositySolar),24,246,13,LIGHTGRAY);
      uiText("M mass | arrows age | Space play | T field",24,267,13,SKYBLUE);
      DrawRectangle(24,282,308,5,DARKGRAY);DrawRectangle(24,282,int(308*evolutionAge),5,SKYBLUE);
     }else if(deep&&!deepSystem.empty()&&deepPlanetId>=0&&deepPlanetModel){
      const auto& model=*deepPlanetModel;double altitude=deepPlanetCam.position.length()-deepGround(deepPlanetCam.position.unit());
      uiText("PROCEDURAL PLANET / not observed",24,183,14,SKYBLUE);
      uiText(deepSystem[std::size_t(deepPlanetId)].id.c_str(),24,204,13,LIGHTGRAY);
      uiText(TextFormat("Altitude %.3g m | %s",altitude,exoBiomeName(model.biome)),24,225,13,LIGHTGRAY);
      uiText(TextFormat("Climate %.0f K | %.2g m/s",model.temperatureK,deepPlanetCam.speed),24,246,13,LIGHTGRAY);
      uiText(deepRadial<0?"Descending to ground":deepRadial>0?"Ascending to orbit":"P descend | O/B ascend",24,267,13,SKYBLUE);
      uiText("WASD fly | Q/E altitude | RMB look",24,288,13,SKYBLUE);
      uiText("T atmosphere | C clouds | V ocean",24,309,13,LIGHTGRAY);
     }else if(deep&&!deepSystem.empty()){
      uiText("PROCEDURAL STAR SYSTEM / not observed",24,183,14,SKYBLUE);
      uiText(deepSystem.front().id.c_str(),24,204,13,LIGHTGRAY);
      uiText(TextFormat("%zu orbiting bodies | %.3g AU",deepSystemIds.size(),deepSystemCam.position.length()*pcAu),24,225,13,LIGHTGRAY);
      uiText(deepSystem[std::size_t(deepBody)].id.c_str(),24,246,13,RAYWHITE);
      uiText("PgUp/PgDn or click: select | F approach",24,267,13,SKYBLUE);
      uiText("P land | O system view | B return",24,288,13,SKYBLUE);
      uiText("WASD QE fly | RMB look | wheel speed",24,309,13,SKYBLUE);
     }else if(deep){
      uiText(deepRenderer.photographed()?"Survey image / simulated depth and stars":"SYNTHETIC MODEL / not observed",24,183,14,SKYBLUE);
      uiText(deepKind<DeepKind::cluster?TextFormat("%.1f billion virtual stars | %d ray steps",double(deepRenderer.population())/1e9,raySteps):TextFormat("Seed %u | %zu particles | %d ray steps",modelSeed,modelCount,raySteps),24,204,13,LIGHTGRAY);
      uiText("M morphology | N seed | T dust",24,225,13,LIGHTGRAY);
      uiText("C stars | X count | L quality | O reset",24,246,13,LIGHTGRAY);
      uiText(deepFrame?"B exit galaxy | WASD QE fly | RMB look":"B return | WASD QE fly | RMB look",24,267,13,SKYBLUE);
      if(deepKind<DeepKind::cluster){uiText("Click select | F approach | Z focus",24,288,13,SKYBLUE);if(deepTarget){
       std::string label=deepTarget->id;
       if(isProcedural(*deepTarget)&&!deepGalaxyId.empty()){
        auto split=label.rfind('-');if(split!=std::string::npos)label=deepGalaxyId+"::"+label.substr(split+1);
        if(IsKeyPressed(KEY_Y))SetClipboardText(label.c_str());
       }
       uiText(inspector_ui::fit(label+(isProcedural(*deepTarget)?" / model":" / observed"),330,13).c_str(),24,309,13,LIGHTGRAY);
       uiText((std::string("Y copy ID | / search | ")+units((deepTarget->position-deepCamera.position*deepRenderer.radiusPc()).length())).c_str(),24,328,12,SKYBLUE);
      }else if(deepRenderer.observedCount())uiText(TextFormat("%zu catalog | %zu Gaia page stars",deepRenderer.observedCount(),deepRenderer.archiveCount()),24,309,13,LIGHTGRAY);if(!notice.empty())uiText(notice.c_str(),24,330,13,ORANGE);}
     }else if(terrain){
      uiText(TextFormat("Altitude: %.2f m | seed %u",surface.altitude(),surface.seed),24,183,14,SKYBLUE);
      if(effects.exoplanet){
       auto& model=*effects.exoplanet;
       if(auto drainage=model.hydrology()){
        auto sample=drainage->sample(surface.radial());double bed=model.height(surface.radial()),depth=surface.ocean?model.waterDepth(surface.radial(),bed):0.;
        uiText(TextFormat("Basin %d | runoff %.1f | water %.0f m",sample.basin,sample.runoff,depth),24,286,12,ORANGE);
       }else uiText(TextFormat("Model climate %.0f K%s | %s",model.temperatureK,model.temperatureAssumed?" (assumed)":" (equilibrium)",model.radiusAssumed?"assumed radius":"catalog/model radius"),24,286,12,ORANGE);
      }
      if(effects.exoplanet){auto cf=exoClimate(*effects.exoplanet,jd);auto cw=sampleClimate(cf,surface.radial(),surface.groundRadius()-surface.radiusM);
       if(cf.enabled){uiText(TextFormat("Weather %.0f K | wind %.1f m/s | %s",cw.temperatureK,cw.wind.length(),cw.snow>.12?"snow":cw.rain>.12?"rain":cw.fog>.12?"fog":"clear"),24,306,12,SKYBLUE);uiText("Space: time / [ ]: season and weather rate",24,321,12,LIGHTGRAY);}
      }
      uiText(renderer.terrainPathActive()?TextFormat("Path | %d spp | %zu pages",renderer.terrainPathSamples(),renderer.terrainColorCache()):TextFormat("%s %zu patches | %zu pages | %zu props",renderer.terrainGpuActive()?"GPU":"CPU",renderer.terrainTiles(),renderer.terrainColorCache(),renderer.terrainScatterCount()),24,204,13,LIGHTGRAY);
      uiText(effects.exoplanet?"P land | O/B orbit":"P descend | O orbit | B return | N seed",24,225,13,LIGHTGRAY);
      
      uiText(TextFormat("Pitch %.0f | roll %.0f | L detail",surface.pitch*180/pi,surface.roll*180/pi),24,246,13,LIGHTGRAY);
      uiText(autoLinked?"Ascend to return to atlas automatically":prefs.compatibility?"Compatibility mode | F10 Photographic":"T air | C clouds | V ocean | J/K Sun",24,267,13,SKYBLUE);
     }
     else{
      std::string sunDist=units(cam.position.length()),speed=units(cam.speed);
      uiText(("Sun distance: "+sunDist+" | "+speed+"/s").c_str(),24,183,14,SKYBLUE);
      if(renderer.stellarFallback())uiText(TextFormat("Stars CPU %d px | %zu objects",renderer.stellarFallbackResolution(),renderer.candidates()),24,204,13,ORANGE);
      else uiText(TextFormat("GLSL | obs %d | micro %d",renderer.stellarObservationResolution(),renderer.stellarMicroResolution()),24,204,13,LIGHTGRAY);
      if(gaia&&gaiaArchive.available())uiText(TextFormat("%s: %zu/%zu pages | %zu stars",gaiaArchive.release().c_str(),gaiaArchive.residentPages(),gaiaArchive.pages(),gaiaArchive.objects().size()),24,244,12,SKYBLUE);
      uiText(TextFormat("G %s | L %zu | %s",gaia?(gaiaArchive.available()?gaiaArchive.release().c_str():gaiaSampleLabel.c_str()):athygAvailable?"HYG/AT-HYG":gaiaAvailable?"HYG":"HYG (no Gaia)",budget,filter==0?"sky":kindName(Kind(filter-1))),24,225,13,LIGHTGRAY);
      uiText(TextFormat("JD %.2f | %.0f days/sec",jd,rate),24,246,13,LIGHTGRAY);
      uiText(prefs.proceduralUniverse?TextFormat("U: %zu local / %zu sectors | %.2g virtual",streamedCounts.total(),residentSectors,galaxyDetail.virtualStars):"U: observed only",24,286,13,prefs.proceduralUniverse?ORANGE:LIGHTGRAY);
      uiText(filter==3?"Galaxy hue: redshift | comoving flat LCDM":traced?TextFormat("Path tracing | %d spp | %dx%d",pathRenderer.samples(),pathRenderer.width(),pathRenderer.height()):flight.active?"In flight (manual input cancels)":solar?TextFormat("Map %d | Cloud %d | VT %zu",renderer.orbitalMapWidth(),renderer.cloudMapWidth(),renderer.orbitalColorPages()):"Solar detail appears within 500 AU",24,267,13,SKYBLUE);
     }
     if(prefs.showFps)uiText(TextFormat("%d FPS",GetFPS()),uw-95,12,16,LIME);if(prefs.showProvenance)uiText((dataStatus+" | "+std::to_string(observedCount)+" observed/local objects").c_str(),24,uh-16,12,LIGHTGRAY);
     if(deep&&!evolution){uiText(modelLabel.c_str(),24,uh-42,14,SKYBLUE);}
     }
    }
    if(showInspector){
     std::optional<double> distance;
     if(terrain)distance=surface.position.length()/metresPerPc;
     else if(auto pivot=selectedPivot())distance=((navExo>=0?localExo.position:cam.position)-pivot->first).length();
     ObjectInfo info=selected>=offset?solarObjectInfo(selected-offset,jd,distance):catalogObjectInfo(objects[std::size_t(selected)],distance);
     auto addInfo=[&](InfoTab tab,std::string label,std::string value,InfoOrigin origin=InfoOrigin::derived,int target=-1){info.page(tab).push_back({std::move(label),std::move(value),origin,target});};
     if(resolvedSolar&&selected==offset+resolvedSolar)addInfo(InfoTab::overview,"Altitude",infoNumber(solarView.altitude())+" m");
     if(resolvedExo>=0&&selected==resolvedExo){auto model=exoplanetSurface(objects[std::size_t(resolvedExo)]);addInfo(InfoTab::overview,"Altitude",infoNumber(planetView.altitude())+" m");addInfo(InfoTab::overview,"Local region",exoRegionName(model.region(planetView.radial())),InfoOrigin::model);}
     if(terrain){
      addInfo(InfoTab::overview,"Altitude",infoNumber(surface.altitude())+" m");
      if(effects.exoplanet){const auto& model=*effects.exoplanet;
       addInfo(InfoTab::overview,"Local region",exoRegionName(model.region(surface.radial())),InfoOrigin::model);
       auto climate=exoClimate(model,jd);auto weather=sampleClimate(climate,surface.radial(),surface.groundRadius()-surface.radiusM);
       if(climate.enabled){addInfo(InfoTab::overview,"Local temperature",infoNumber(weather.temperatureK)+" K",InfoOrigin::model);addInfo(InfoTab::overview,"Wind",infoNumber(weather.wind.length())+" m/s",InfoOrigin::model);}
      }
     }
     if(selected>=offset){
      int id=selected-offset,parent=id>=moonId?satelliteParent(id):id==0?0:id;
      if(id>=moonId)addInfo(InfoTab::system,"Parent",solarBodyName(parent),InfoOrigin::reference,offset+parent);
      else if(id>0)addInfo(InfoTab::system,"Primary","Sun",InfoOrigin::reference,offset);
      if(id==0)for(int j=1;j<=8;++j)addInfo(InfoTab::system,"Planet",solarBodyName(j),InfoOrigin::reference,offset+j);
      for(int j=moonId;j<=lastSolarBody;++j)if(satelliteParent(j)==parent)addInfo(InfoTab::system,"Satellite",solarBodyName(j),InfoOrigin::reference,offset+j);
     }else{
      const auto& o=objects[std::size_t(selected)];
      if(std::size_t(selected)>=minorStart&&std::size_t(selected)<minorStart+minor.size()&&isMinor(o.kind)){
       const auto& orbit=minor[std::size_t(selected)-minorStart];addInfo(InfoTab::orbit,"Semi-major axis",infoNumber(orbit.a)+" AU",InfoOrigin::catalog);addInfo(InfoTab::orbit,"Eccentricity",infoNumber(orbit.e),InfoOrigin::catalog);addInfo(InfoTab::orbit,"Inclination",infoNumber(orbit.i)+" deg",InfoOrigin::catalog);addInfo(InfoTab::orbit,"Period",infoNumber(365.25*std::pow(orbit.a,1.5))+" days");addInfo(InfoTab::orbit,"Elements epoch",infoNumber(orbit.epoch,10)+" JD",InfoOrigin::catalog);
      }
      auto sys=exoplanetSystems.find(o.hostName.empty()?o.id:o.hostName);if(sys==exoplanetSystems.end()&&o.hostName.empty())sys=exoplanetSystems.find(o.name);
      if(sys!=exoplanetSystems.end()){
       int primary=-1;
       if(inspector.tab==InfoTab::system&&!o.hostName.empty()){
        auto matches=[&](int index){return index>=0&&std::size_t(index)<objects.size()&&objects[index].kind==Kind::star&&!objects[index].localBody&&(objects[index].id==sys->first||objects[index].name==sys->first);};
        if(inspectorHost!=sys->first||(inspectorPrimary>=0&&!matches(inspectorPrimary))){
         inspectorHost=sys->first;auto it=std::find_if(objects.begin(),objects.end(),[&](const Object& candidate){return candidate.kind==Kind::star&&!candidate.localBody&&(candidate.id==sys->first||candidate.name==sys->first)&&(candidate.position-o.position).length()<1e-4;});
         inspectorPrimary=it==objects.end()?-1:int(it-objects.begin());
        }primary=inspectorPrimary;
       }
       addInfo(InfoTab::system,"Primary",sys->first,isProcedural(o)?InfoOrigin::model:InfoOrigin::catalog,primary);
       std::size_t count=0;for(auto id:sys->second)if(id<objects.size()&&(prefs.proceduralUniverse||!isProcedural(objects[id])))++count;
       addInfo(InfoTab::system,"Listed bodies",std::to_string(count));
       for(auto id:sys->second){if(id>=objects.size()||int(id)==selected||(!prefs.proceduralUniverse&&isProcedural(objects[id])))continue;const auto& member=objects[id];
        addInfo(InfoTab::system,infoType(member),member.name.empty()?member.id:member.name,isProcedural(member)?InfoOrigin::model:InfoOrigin::catalog,int(id));}
      }
     }
     auto result=drawObjectInspector(info,inspector,inspectorRect(uw,uh,inspector.expanded),uiZoom,prefs.fontScale,terrain,!searching,(resolvedSolar&&selected==offset+resolvedSolar&&solarView.altitude()<10000.)||(resolvedExo>=0&&selected==resolvedExo&&planetView.altitude()<10000.));
     if(result.action==InspectorAction::focus)focus();
     else if(result.action==InspectorAction::approach&&!terrain)target(true);
     else if(result.action==InspectorAction::land)land();
     else if(result.action==InspectorAction::orbit){if(terrain)leaveTerrain();else ascend();}
     else if(result.action==InspectorAction::select&&!terrain){selected=result.target;filter=0;orbitZoom=false;renderer.clearHits();}
     if(compactHud){if(prefs.showFps)uiText(TextFormat("%d FPS",GetFPS()),uw-95,12,16,LIME);if(prefs.showProvenance)uiText(inspector_ui::fit(dataStatus,uw-24,12).c_str(),24,uh-16,12,LIGHTGRAY);}
    }
    if(searching||!notice.empty()){int y=compactHud?145:375;DrawRectangle(12,y,std::min(uw-24,358),42,Color{11,20,37,255});uiText(inspector_ui::fit(searching?"Search: "+search+"_ [Enter]":notice,330,15).c_str(),24,y+12,15,RAYWHITE);}
    if(hud&&!searching){
     const char* labels[]={"Solar system","Nearby stars","Stellar atlas","Galaxy survey","Land (P)","Deep space","Black hole","Settings (F10)","Auto quality","Save position","Load position","Back to atlas","Maps (F8)","Focus (Z)","Approach (Shift+F)"};
     for(int i=0;i<15;++i){
      std::string label=labels[i];if(i==8)label+=autoQuality?": On":": Off";
      if(button(menuButton(uw,i),label.c_str(),uiZoom,prefs.fontScale)){
       if(i<4)preset(i+1);else if(i==4){if(deep&&!evolution&&!deepSystem.empty())landDeepPlanet();else if(!deep)land();}else if(i==5)enterDeep();else if(i==6)enterBlack();
       else if(i==7)openSettings();
       else if(i==8)autoQuality=!autoQuality;
       else if(i==9&&!smoke&&!inputTest&&!safeLaunch)notice=save()?"Settings saved":"Settings save failed";
       else if(i==10&&!smoke&&!inputTest&&!safeLaunch)notice=restore()?"Settings restored":"No valid saved settings";
       else if(i==11){if(terrain)leaveTerrain();else if(deep){if(!evolution&&!deepSystem.empty()){if(!ascendDeepPlanet())exitDeepSystem(true);}else leaveDeep(true);}else if(!black)ascend();black=false;renderer.clearHits();}
       else if(i==12&&!smoke&&!inputTest)sciencePanel=true;else if(i==13)focus();else if(i==14&&!terrain&&!black){if(deep&&!evolution&&!deepSystem.empty())flyDeepBody();else if(deep&&!evolution)approachDeepStar();else if(!deep)target(true);}
      }
     }
    }
    if(!smoke&&!inputTest&&hud&&!compactHud){
     auto label=std::string("F8 maps | ")+science.status().substr(0,55);
     int y=deep?350:terrain&&effects.exoplanet?340:336;DrawRectangle(12,y,std::min(uw-24,510),27,Color{11,20,37,235});uiText(label.c_str(),24,y+6,12,SKYBLUE);
    }
    EndMode2D();
    Image opticalFrame{};
    if(smoke>0&&(frames+1)%smoke==0&&frames/smoke>=41){rlDrawRenderBatchActive();opticalFrame=LoadImageFromScreen();}
    EndDrawing();++frames;
    if(inputTest&&frames%30==0)TraceLog(LOG_INFO,"INPUT heartbeat %s",terrain?"planet":"atlas");
    if(smoke>0&&frames%smoke==0){const int stages[]={1,2,3,0,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43};TakeScreenshot(TextFormat("native-smoke-%d.png",stages[frames/smoke-1]));
     if(stages[frames/smoke-1]==36){if(!traced||pathRenderer.samples()<4)throw std::runtime_error("Path accumulation regression");Image im=LoadImageFromScreen();if(!im.data)throw std::runtime_error("Path screenshot unavailable");auto p=GetImageColor(im,im.width/2,im.height/2);UnloadImage(im);if(int(p.r)+p.g+p.b<30)throw std::runtime_error("Path day-side pixel dark");TraceLog(LOG_INFO,"Path tracing day-side pixel validated");}
     if(stages[frames/smoke-1]==37&&(!traced||pathRenderer.samples()!=smoke))throw std::runtime_error("Path camera reset regression");
     if(stages[frames/smoke-1]==39||stages[frames/smoke-1]==40){if(!renderer.terrainPathActive()||renderer.terrainPathSamples()<1)throw std::runtime_error("Terrain path render regression");if(stages[frames/smoke-1]==40){Image im=LoadImageFromScreen();if(!im.data)throw std::runtime_error("Terrain screenshot unavailable");auto p=GetImageColor(im,im.width/2,im.height/2);UnloadImage(im);if(int(p.r)+p.g+p.b<30)throw std::runtime_error("Terrain path day-side pixel dark");TraceLog(LOG_INFO,"Terrain path day-side pixel validated");}}
     int st=stages[frames/smoke-1];
     if(st==41||st==42||st==43){
      Image im=opticalFrame;if(!im.data)throw std::runtime_error("Stellar screenshot unavailable");
      auto intensity=[&](int x,int y){auto p=GetImageColor(im,x,y);return int(p.r)+p.g+p.b;};
      bool ok=true;
      if(st==41||st==42)ok=intensity(im.width/2,im.height/2)>120;
      else{int dx=int(im.height/(2*std::tan(pi/6))*.2);int bx=im.width/2+dx,fy=im.height/2;int faint=im.width/2-dx;auto peak=[&](int cx,int cy,int range){int v=0;for(int y=cy-range;y<=cy+range;++y)for(int x=cx-range;x<=cx+range;++x)v=std::max(v,intensity(x,y));return v;};int bright=peak(bx,fy,1),weak=peak(faint,fy,1),wing=peak(bx+4,fy,1);TraceLog(LOG_INFO,"Optical fixture: bright=%d faint=%d wing=%d",bright,weak,wing);ok=bright>weak+80&&wing>25;}
      UnloadImage(im);if(!ok)throw std::runtime_error("Stellar optical pixel regression");TraceLog(LOG_INFO,"Stellar optical pixels validated: %d",st);
     }
    }
   }
   if(!smoke&&!inputTest&&!safeLaunch&&!save())std::cerr<<"Could not save settings\n";
  }
  ua::unloadUiFont();CloseWindow();return 0;
 }catch(const std::exception& e){TraceLog(LOG_ERROR,"Universal Atlas: %s",e.what());return 1;}
}
