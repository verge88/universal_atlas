#include "atlas/core.hpp"
#include "atlas/solar.hpp"
#include "atlas/renderer.hpp"
#include "raylib.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <filesystem>
using namespace ua;
static const char* modeName(Mode m){switch(m){case Mode::solar:return "Solar system / AU";case Mode::local:return "Solar neighborhood / pc";case Mode::galactic:return "Star catalog / pc";case Mode::cosmic:return "Galaxy survey / comoving pc";default:return "Synthetic planet / radius";}}
static std::string num(double n){return TextFormat("%.6g",n);}
static void reset(ua::Camera& c,Mode m){
 double r=m==Mode::solar?35:m==Mode::local?35:m==Mode::galactic?2500:2e9;
 c.position={r*.45,r*.6,r};c.lookAt({});c.speed=r*.25;
}
static void focus(ua::Camera& c,Vec p,double d){c.position=p+Vec{d*.35,d*.45,d};c.lookAt(p);c.speed=d*.25;}
int main(int argc,char** argv){
 std::filesystem::path catalogPath=std::filesystem::path(GetApplicationDirectory())/"data"/"catalog.tsv";
 bool check=false;int smoke=0;
 for(int i=1;i<argc;++i){std::string a=argv[i];if(a=="--catalog"&&i+1<argc)catalogPath=argv[++i];else if(a=="--check-data")check=true;else if(a=="--smoke"&&i+1<argc)smoke=std::stoi(argv[++i]);else{std::cerr<<"Usage: UniversalAtlas [--catalog path] [--check-data] [--smoke frames]\n";return 2;}}
 try{
  auto objects=loadCatalog(catalogPath);
  std::size_t stars=0,exos=0,galaxies=0;for(const auto& o:objects){if(o.kind==Kind::star)++stars;else if(o.kind==Kind::exoplanet)++exos;else ++galaxies;}
  std::cout<<"Native catalog: "<<objects.size()<<" records ("<<stars<<" stars, "<<exos<<" exoplanet hosts, "<<galaxies<<" galaxy records)\n";
  if(check)return 0;
  const SpatialIndex spatial(objects);
  const bool gaiaAvailable=std::any_of(objects.begin(),objects.end(),isGaia);
  std::cout<<"Spatial index: "<<spatial.nodeCount()<<" nodes; Gaia: "<<(gaiaAvailable?"available":"not included")<<"\n";
  SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);InitWindow(1280,800,"Universal Atlas Native 0.3.0");if(!IsWindowReady())return 3;SetWindowMinSize(700,480);SetTargetFPS(60);SetExitKey(KEY_NULL);
  {
   Renderer renderer;Mode mode=Mode::local;ua::Camera cam;reset(cam,mode);int selected=-1,filter=0;bool searching=false,hud=true,physical=false,gaia=false;std::size_t budget=32768;std::string search;
   double jd=std::clamp(2440587.5+std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count()/86400,minJD,maxJD),rate=0;
   unsigned seed=42;double yaw=.8,pitch=.35,radius=3;int frames=0;
   auto switchMode=[&](Mode m){renderer.clearHits();mode=m;selected=-1;filter=0;searching=false;search.clear();if(m==Mode::terrain)renderer.rebuildTerrain(seed);else reset(cam,m);};
   auto target=[&]{if(selected<0)return;if(mode==Mode::solar){Vec p=selected==0?Vec{}:planetPosition(planets.at(std::size_t(selected-1)),jd);focus(cam,p,selected==0?3:.35);}else if(mode!=Mode::terrain){const auto& o=objects.at(std::size_t(selected));focus(cam,o.position,mode==Mode::local?2.:mode==Mode::galactic?50.:1e7);}};
   while(!WindowShouldClose()){
    float dt=GetFrameTime();int w=GetScreenWidth(),h=GetScreenHeight();
    if(smoke>0&&frames>0&&frames%smoke==0){if(mode==Mode::local)switchMode(Mode::galactic);else if(mode==Mode::galactic)switchMode(Mode::cosmic);else if(mode==Mode::cosmic)switchMode(Mode::solar);else if(mode==Mode::solar)switchMode(Mode::terrain);else break;}
    if(IsKeyPressed(KEY_ESCAPE)){if(searching)searching=false;else break;}
    if(IsKeyPressed(KEY_F11))ToggleFullscreen();
    if(IsKeyPressed(KEY_SLASH)){searching=mode!=Mode::terrain;search.clear();while(GetCharPressed()>0){}}
    if(searching){
     int c;while((c=GetCharPressed())>0)if(c>=32&&c<=126&&search.size()<100)search+=char(c);
     if(IsKeyPressed(KEY_BACKSPACE)&&!search.empty())search.pop_back();
     if(IsKeyPressed(KEY_ENTER)){searching=false;selected=-1;auto q=lowercase(search);if(!q.empty()){
      if(mode==Mode::solar){if(std::string("sun").find(q)!=std::string::npos)selected=0;else for(std::size_t i=0;i<planets.size();++i)if(lowercase(planets[i].name).find(q)!=std::string::npos){selected=int(i)+1;break;}}
      else{auto it=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return lowercase(o.name+" "+o.id).find(q)!=std::string::npos;});if(it!=objects.end()){Mode dest=it->kind==Kind::galaxy?Mode::cosmic:it->distancePc<=30?Mode::local:Mode::galactic;switchMode(dest);if(it->kind==Kind::star&&it->id!="Sun")gaia=isGaia(*it);selected=int(it-objects.begin());}}
      target();
     }}
    }else{
     if(IsKeyPressed(KEY_ONE))switchMode(Mode::solar);if(IsKeyPressed(KEY_TWO))switchMode(Mode::local);if(IsKeyPressed(KEY_THREE))switchMode(Mode::galactic);if(IsKeyPressed(KEY_FOUR))switchMode(Mode::cosmic);if(IsKeyPressed(KEY_FIVE))switchMode(Mode::terrain);
     if(IsKeyPressed(KEY_H))hud=!hud;if(IsKeyPressed(KEY_F))target();if(IsKeyPressed(KEY_HOME)&&mode!=Mode::terrain)reset(cam,mode);
     if(IsKeyPressed(KEY_TAB)){filter=(filter+1)%4;selected=-1;renderer.clearHits();}
     if(IsKeyPressed(KEY_G)&&gaiaAvailable&&(mode==Mode::local||mode==Mode::galactic)){gaia=!gaia;selected=-1;renderer.clearHits();}
     if(IsKeyPressed(KEY_L))budget=budget==8192?32768:budget==32768?65536:8192;
     if(mode==Mode::solar){if(IsKeyPressed(KEY_SPACE))rate=rate==0?30:0;if(IsKeyPressed(KEY_LEFT_BRACKET))rate=rate==0?-1:rate-30;if(IsKeyPressed(KEY_RIGHT_BRACKET))rate=rate==0?1:rate+30;rate=std::clamp(rate,-365.,365.);if(IsKeyPressed(KEY_R))physical=!physical;jd=std::clamp(jd+rate*dt,minJD,maxJD);}
     auto delta=GetMouseDelta();float wheel=GetMouseWheelMove();
     if(mode==Mode::terrain){if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)){yaw+=delta.x*.005;pitch=std::clamp(pitch+delta.y*.005,-1.5,1.5);}radius=std::clamp(radius*std::exp(-wheel*.12),1.012,8.);if(IsKeyPressed(KEY_N))renderer.rebuildTerrain(++seed);}
     else{
      if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT))cam.turn(delta.x,delta.y);
      cam.speed=std::clamp(cam.speed*std::exp(wheel*.25),1e-8,1e11);
      cam.move(int(IsKeyDown(KEY_W))-int(IsKeyDown(KEY_S)),int(IsKeyDown(KEY_D))-int(IsKeyDown(KEY_A)),int(IsKeyDown(KEY_E))-int(IsKeyDown(KEY_Q)),dt,IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));
      if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){auto p=GetMousePosition();if(!hud||p.x>350||p.y>276){auto hit=renderer.pick(p.x,p.y);if(hit)selected=int(*hit);}}
     }
    }
    BeginDrawing();ClearBackground(Color{3,6,14,255});
    if(mode==Mode::terrain)renderer.terrain(yaw,pitch,radius);else if(mode==Mode::solar)renderer.solar(cam,jd,selected,w,h,physical);else renderer.catalog(objects,spatial,cam,mode,gaia,filter,selected,w,h,budget);
    if(hud){
     DrawRectangle(12,12,338,264,Color{11,20,37,235});DrawText("UNIVERSAL ATLAS NATIVE",24,24,20,RAYWHITE);DrawText(modeName(mode),24,52,16,SKYBLUE);
     DrawText("1 Solar   2 Local   3 Stars",24,78,15,LIGHTGRAY);DrawText("4 Galaxies   5 Terrain   / Search",24,98,15,LIGHTGRAY);DrawText("WASD QE fly | RMB look | Shift boost",24,120,14,LIGHTGRAY);DrawText("Wheel speed | F focus | Home reset",24,140,14,LIGHTGRAY);DrawText("H HUD | F11 fullscreen | Tab filter",24,160,14,LIGHTGRAY);
     if(mode==Mode::solar){DrawText(TextFormat("JD %.2f | %.0f days/sec",jd,rate),24,187,14,SKYBLUE);DrawText("Space time | [ ] rate | R physical sizes",24,208,13,LIGHTGRAY);}
     else if(mode==Mode::terrain){DrawText(TextFormat("Synthetic seed %u | height %.0f km",seed,(radius-1)*6371),24,187,14,SKYBLUE);DrawText("RMB orbit | Wheel zoom | N new seed",24,208,13,LIGHTGRAY);}
     else{DrawText(TextFormat("Catalog: %zu records | speed %.3g pc/s",objects.size(),cam.speed),24,187,14,SKYBLUE);DrawText(filter==0?"All types":filter==1?"Stars only":filter==2?"Exoplanet hosts only":"Galaxies only",24,208,13,LIGHTGRAY);DrawText(TextFormat("%zu GPU points | %zu tiles | %zu uploads",renderer.candidates(),renderer.tiles(),renderer.uploads()),24,228,13,SKYBLUE);DrawText(TextFormat("G %s | L %zu point budget",gaia?"Gaia":gaiaAvailable?"HYG":"HYG (no Gaia)",budget),24,248,13,LIGHTGRAY);}
     DrawFPS(w-95,12);
     if(selected>=0&&mode!=Mode::terrain){DrawRectangle(12,h-112,w-24,100,Color{11,20,37,235});
      if(mode==Mode::solar){const char* name=selected==0?"Sun":planets[std::size_t(selected-1)].name;DrawText(name,24,h-101,20,RAYWHITE);DrawText("JPL approximate ephemerides (1800-2050)",24,h-72,14,LIGHTGRAY);}
      else{const auto& o=objects[std::size_t(selected)];DrawText(o.name.c_str(),24,h-102,20,RAYWHITE);DrawText((o.id+" | "+o.source).c_str(),24,h-76,15,LIGHTGRAY);DrawText(("Distance: "+num(o.distancePc)+" pc"+(o.kind==Kind::exoplanet?" | host position":o.kind==Kind::galaxy?" | check distance convention":"")).c_str(),24,h-51,15,SKYBLUE);}
     }
    }
    if(searching){DrawRectangle(12,282,w-24,48,Color{11,20,37,255});DrawText(("Search: "+search+"_  [Enter]").c_str(),24,297,18,RAYWHITE);}
    EndDrawing();++frames;
    if(smoke>0&&frames%smoke==0)TakeScreenshot(TextFormat("native-smoke-%d.png",int(mode)));
   }
  }
  CloseWindow();return 0;
 }catch(const std::exception& e){std::cerr<<"Universal Atlas: "<<e.what()<<"\n";return 1;}
}
