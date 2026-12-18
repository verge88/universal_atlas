#include "atlas/ui_font.hpp"
#include "atlas/settings_menu.hpp"
#include "raylib.h"
#include <algorithm>
#include <string>
namespace ua {
namespace {
constexpr Color bg{8,14,25,255},panel{16,27,43,255},line{44,65,88,255},blue{76,148,220,255},muted{159,179,201,255},white{235,243,255,255};
float zoom=1,font=1;
Vector2 mouse(){auto p=GetMousePosition();return {p.x/zoom,p.y/zoom};}
int fontSize(int n){return std::max(10,int(std::round(n*font)));}
bool click(Rectangle r){return CheckCollisionPointRec(mouse(),r)&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);}
void text(const char* s,int x,int y,int size=16,Color c=white){ua::drawUiText(s,x,y,fontSize(size),c);}
bool btn(Rectangle r,const char* s,bool selected=false){
 bool hover=CheckCollisionPointRec(mouse(),r);
 DrawRectangleRounded(r,.18f,8,selected?blue:hover?Color{39,63,88,255}:panel);DrawRectangleLinesEx(r,1,line);
 text(s,int(r.x+(r.width-ua::measureUiText(s,fontSize(15)))*.5f),int(r.y+(r.height-fontSize(15))*.5f),15);
 return click(r);
}
struct Rows{
 int x,y,w;
 void caption(const char* label){text(label,x,y+9,15);DrawLine(x,y+39,x+w,y+39,line);}
 void toggle(const char* label,bool& v,bool enabled=true){
  caption(label);Rectangle r{float(x+w-89),float(y+3),89,30};
  if(enabled){if(btn(r,v?"ON":"OFF",v))v=!v;}else{text("Unavailable",x+w-100,y+10,13,muted);}y+=43;
 }
 void choice(const char* label,int& v,const char* const* names,int count){
  caption(label);int xx=x+w-190;
  if(btn({float(xx),float(y+3),28,30},"<"))v=(v+count-1)%count;
  text(names[std::clamp(v,0,count-1)],xx+35,y+10,14);
  if(btn({float(x+w-28),float(y+3),28,30},">"))v=(v+1)%count;y+=43;
 }
 void slider(const char* label,double& v,double lo,double hi,double step){
  caption(label);float start=float(x+w-190),width=130;
  Rectangle hit{start-8,float(y),width+16,36};
  if(CheckCollisionPointRec(mouse(),hit)&&IsMouseButtonDown(MOUSE_BUTTON_LEFT)){
   double t=std::clamp(double((mouse().x-start)/width),0.,1.);v=std::clamp(lo+std::round((hi-lo)*t/step)*step,lo,hi);
  }
  DrawRectangle(int(start),y+17,int(width),4,line);
  float q=float((v-lo)/(hi-lo));DrawRectangle(int(start),y+17,int(width*q),4,blue);DrawCircle(int(start+width*q),y+19,7,white);
  text(TextFormat("%.2f",v),x+w-50,y+10,14);y+=43;
 }
};
}
MenuAction SettingsMenu::draw(bool gaiaAvailable,double uiScale,double fontScale){
 zoom=float(std::min({uiScale,GetScreenWidth()/700.,GetScreenHeight()/480.}));font=float(fontScale);
 const int w=int(GetScreenWidth()/zoom),h=int(GetScreenHeight()/zoom);
 ClearBackground(bg);
 Camera2D camera{};camera.zoom=zoom;BeginMode2D(camera);
 struct EndUI{~EndUI(){EndMode2D();}} guard;
 const int left=20,side=145,x=left+side+24,bodyWidth=w-x-24;
 text("UNIVERSAL ATLAS",left,18,23);
 text("Settings",x,55,26);
 text("Changes are applied only with Apply or OK.",x,88,14,muted);
 const char* tabs[]={"Graphics","Display","Controls","Simulation","Planet effects","Deep space","Black holes","Interface","Photographic","Lighting","Stars"};
 for(int i=0;i<11;++i)if(btn({float(left),float(62+32*i),float(side),30},tabs[i],tab_==i))tab_=i;
 DrawLine(left+side+10,56,left+side+10,h-64,line);
 Rows r{x,116,bodyWidth};auto& p=draft_.prefs;
 const char* quality[]={"Low","Medium","High"};
 const char* sizes[]={"960 x 540","1280 x 800","1600 x 900","1920 x 1080","3000 x 2000"};
 const char* fps[]={"30 FPS","60 FPS","120 FPS","Unlimited"};
 switch(tab_){
 case 0:{
  r.choice("Quality preset",draft_.quality,quality,3);r.toggle("Automatic quality",draft_.automatic);
  int v=p.fps==30?0:p.fps==60?1:p.fps==120?2:3;r.choice("Frame rate limit",v,fps,4);p.fps= v==0?30:v==1?60:v==2?120:0;
  r.toggle("Vertical sync",p.vsync);
  text("High: up to 131072 observed + model objects.",x,r.y+10,13,muted);break;
 }
 case 1:r.choice("Window resolution",p.windowSize,sizes,5);r.toggle("Fullscreen",p.fullscreen);text("Fullscreen uses the current display mode.",x,r.y+10,13,muted);break;
 case 2:r.slider("Mouse sensitivity",p.sensitivity,.25,3,.05);r.slider("Movement multiplier",p.movement,.25,3,.05);r.toggle("Invert vertical look",p.invertY);text("WASD / QE fly, RMB look, Shift boost.",x,r.y+10,14,muted);break;
 case 3:r.slider("Play rate (days/sec)",p.timeRate,1,365,1);r.toggle("Use Gaia DR3 layer",draft_.gaia,gaiaAvailable);r.toggle("Physical body markers",draft_.physical);text("Solar ephemerides: 1800-2050, approximate JPL.",x,r.y+10,13,muted);break;
 case 4:{r.toggle("GPU height displacement",p.gpuTerrain);r.toggle("Virtual surface textures (Exo 8K / 32K / 64K)",p.virtualTextures);double cache=p.textureCacheMiB;r.slider("Color atlas budget (MiB)",cache,8,32,8);p.textureCacheMiB=int(cache);r.toggle("Atmospheric scattering",p.atmosphere);r.toggle("Clouds",p.clouds);r.toggle("Oceans (supported worlds)",p.ocean);r.toggle("PBR surface materials",p.materialDetail,!p.compatibility);text("PBR uses advanced mode (Photographic > Compatibility OFF).",x,r.y+5,12,muted);break;}
 case 5:r.toggle("Procedural universe (fictional)",p.proceduralUniverse);r.toggle("Interstellar dust",p.dust);r.toggle("Synthetic star particles",p.modelStars);text("U toggles the model. Synthetic objects are not observations.",x,r.y+10,13,muted);break;
 case 6:r.toggle("Gravitational lensing",p.lensing);r.toggle("Accretion disk",p.disk);r.toggle("Relativistic brightness",p.shift);r.toggle("Disk texture animation",p.diskMotion);break;
 case 8:r.toggle("Compatibility mode",p.compatibility);r.toggle("HDR scene framebuffer",p.hdr);r.toggle("Temporal supersampling / edge AA",p.temporalAA,p.hdr&&!p.compatibility);r.slider("Exposure (EV)",p.exposure,-3,3,.1);r.toggle("Optical glow / bloom",p.bloom);r.toggle("Solar-system contrast",p.solarSystemContrast);r.slider("Solar background dim (EV)",p.solarBackgroundDim,0,4,.1);text("Inside 250 AU: dim star background; fade out by 500 AU.",x,r.y+3,12,muted);break;
 case 10:r.toggle("Compatibility star renderer",p.compatibilityStars);r.toggle("Enhanced surface detail",p.starSurfaceDetail);r.toggle("Animate photosphere",p.starAnimation);r.toggle("Corona / prominences",p.starCorona);r.slider("Animation speed",p.starAnimationRate,.1,4,.1);r.slider("Stellar activity (visual)",p.starActivity,0,2,.1);text("Both renderers animate. Physical luminosity unchanged.",x,r.y+3,12,muted);break;
 case 9:{
  r.toggle("Global path tracing",p.pathTracing);
  double b=p.pathBounces;r.slider("Path vertices",b,2,6,1);p.pathBounces=int(b);
  r.slider("Ray tracing render scale",p.pathScale,.25,1,.05);
  r.toggle("Reflected planetary light",p.reflectedLight);r.toggle("Adapt exposure to distance",p.autoExposure);
  r.toggle("Night-side inspection (visual)",p.nightInspection);
  text("Globes + terrain; atmospheric volumes remain raster.",x,r.y+3,12,muted);break;
 }
 case 7:r.toggle("HUD / navigation menu",draft_.hud);r.toggle("FPS counter",p.showFps);r.toggle("Catalog provenance",p.showProvenance);r.slider("Interface scale",p.uiScale,.75,2.5,.05);r.slider("Font scale",p.fontScale,.75,1.25,.05);text("F10 opens settings even when HUD is hidden.",x,r.y+3,12,muted);break;
 }
 DrawLine(left,h-65,w-20,h-65,line);
 if(btn({20,float(h-50),125,34},"Defaults")){
  auto camera=draft_.camera;double jd=draft_.jd;draft_=Settings{};draft_.camera=camera;draft_.jd=jd;
 }
 if(btn({155,float(h-50),110,34},"Quit"))return MenuAction::quit;
 if(btn({float(w-307),float(h-50),88,34},"Cancel"))return MenuAction::cancel;
 if(btn({float(w-210),float(h-50),88,34},"Apply"))return MenuAction::apply;
 if(btn({float(w-113),float(h-50),93,34},"OK",true))return MenuAction::accept;
 return MenuAction::none;
}
}
