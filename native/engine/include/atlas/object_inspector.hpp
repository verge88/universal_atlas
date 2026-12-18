#pragma once
#include "atlas/object_info.hpp"
#include "atlas/ui_font.hpp"
#include <algorithm>
namespace ua {
struct InspectorState {
 bool expanded=true;
 InfoTab tab=InfoTab::overview;
 int scroll=0;
 std::string identity;
 void select(const ObjectInfo& i){auto key=i.source+"\n"+i.id;if(key!=identity){identity=std::move(key);scroll=0;tab=InfoTab::overview;}}
};
enum class InspectorAction {none,focus,approach,land,orbit,select};
struct InspectorResult {InspectorAction action=InspectorAction::none;int target=-1;};
namespace inspector_ui {
inline constexpr Color panel{24,24,24,244},border{70,70,70,255},muted{170,170,170,255},accent{225,225,225,255},text{242,242,242,255};
inline Color originColor(InfoOrigin o){return o==InfoOrigin::model?Color{184,184,184,255}:o==InfoOrigin::catalog?accent:o==InfoOrigin::derived?Color{199,199,199,255}:muted;}
inline std::string fit(std::string s,int width,int size){
 if(measureUiText(s.c_str(),size)<=width)return s;
 while(!s.empty()&&measureUiText((s+"...").c_str(),size)>width){auto n=s.size()-1;while(n>0&&(static_cast<unsigned char>(s[n])&0xc0)==0x80)--n;s.resize(n);}
 return s+"...";
}
inline std::vector<std::string> wrap(std::string s,int width,int size){
 std::vector<std::string> out;for(char& c:s)if(c=='\n'||c=='\r'||c=='\t')c=' ';
 while(!s.empty()){
  if(measureUiText(s.c_str(),size)<=width){out.push_back(s);break;}
  std::size_t n=1,last=0;
  while(n<=s.size()){while(n<s.size()&&(static_cast<unsigned char>(s[n])&0xc0)==0x80)++n;
   if(measureUiText(s.substr(0,n).c_str(),size)>width)break;last=n;++n;}
  if(!last){last=1;while(last<s.size()&&(static_cast<unsigned char>(s[last])&0xc0)==0x80)++last;}
  auto space=s.rfind(' ',last-1);if(space!=std::string::npos&&space>last/2)last=space;
  out.push_back(s.substr(0,last));s.erase(0,last);while(!s.empty()&&s.front()==' ')s.erase(0,1);
 }
 if(out.empty())out.emplace_back();return out;
}
inline bool control(Rectangle r,const char* label,Vector2 mouse,int size,bool selected=false,bool enabled=true){
 bool hover=enabled&&CheckCollisionPointRec(mouse,r);
 DrawRectangleRounded(r,.20f,6,selected?Color{72,72,72,255}:hover?Color{53,53,53,255}:Color{35,35,35,255});
 if(selected)DrawRectangle(int(r.x+4),int(r.y+r.height-2),int(r.width-8),2,accent);
 auto value=fit(label,int(r.width)-8,size);drawUiText(value.c_str(),int(r.x+(r.width-measureUiText(value.c_str(),size))/2),int(r.y+(r.height-size)/2),size,enabled?text:muted);
 return hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
}
inline InspectorResult drawObjectInspector(const ObjectInfo& info,InspectorState& state,InfoRect r,float zoom,double font,bool terrain,bool interactive,bool nearSurface=false){
 using namespace inspector_ui;
 state.select(info);InspectorResult result;auto m=GetMousePosition();Vector2 mouse{m.x/zoom,m.y/zoom};if(!interactive)mouse={-1000,-1000};
 int small=std::clamp(int(13*font),10,16),normal=std::clamp(int(14*font),11,18),title=std::clamp(int(20*font),15,25);
 DrawRectangleRounded({float(r.x),float(r.y),float(r.w),float(r.h)},.035f,6,panel);
 DrawRectangle(r.x,r.y,3,r.h,info.synthetic?originColor(InfoOrigin::model):accent);
 DrawRectangleLines(r.x,r.y,r.w,r.h,border);
 drawUiText(fit(info.title,r.w-122,title).c_str(),r.x+12,r.y+8,title,text);
 drawUiText(fit(info.type+"  |  "+(info.synthetic?"SYNTHETIC":"CATALOG / REFERENCE"),r.w-24,small).c_str(),r.x+12,r.y+35,small,info.synthetic?originColor(InfoOrigin::model):accent);
 if(control({float(r.x+r.w-97),float(r.y+8),86,24},state.expanded?"Hide (I)":"Info (I)",mouse,small)){state.expanded=!state.expanded;return result;}
 if(!state.expanded){drawUiText(fit(info.source,r.w-24,small).c_str(),r.x+12,r.y+52,small,muted);return result;}
 int tabY=r.y+54,tabW=(r.w-24)/5;
 const char* tabs[]={"Overview","Physical","Orbit","System","Source"};
 for(int k=0;k<5;++k)if(control({float(r.x+12+k*tabW),float(tabY),float(tabW-3),25},tabs[k],mouse,small,int(state.tab)==k)){state.tab=InfoTab(k);state.scroll=0;}
 int start=tabY+32,footer=r.y+r.h-35,lineH=std::max(19,normal+6),capacity=std::max(1,(footer-start-4)/lineH);
 int labelW=std::min(160,(r.w-24)*30/100),badgeW=64,valueW=r.w-36-labelW-badgeW;
 struct Line{std::string label,value;InfoOrigin origin;int target;bool first;};
 std::vector<Line> lines;
 for(const auto& row:info.page(state.tab)){
  bool first=true;for(auto& part:wrap(row.value,std::max(40,valueW-8),normal)){lines.push_back({first?row.label:"",part,row.origin,row.target,first});first=false;}
 }
 if(lines.empty())lines.push_back({"","No additional data for this object.",InfoOrigin::unavailable,-1,true});
 int maxScroll=std::max(0,int(lines.size())-capacity);
 if(r.contains(mouse.x,mouse.y))state.scroll-=int(std::round(GetMouseWheelMove()*3.));
 state.scroll=std::clamp(state.scroll,0,maxScroll);
 for(int j=0;j<capacity&&state.scroll+j<int(lines.size());++j){
  const auto& line=lines[state.scroll+j];int y=start+j*lineH;
  Rectangle row{float(r.x+9),float(y-2),float(r.w-24),float(lineH)};
  bool hover=!terrain&&line.target>=0&&CheckCollisionPointRec(mouse,row);
  if(hover||(j%2==0))DrawRectangleRec(row,hover?Color{64,64,64,255}:Color{32,32,32,180});
  drawUiText(fit(line.label,labelW-5,small).c_str(),r.x+12,y+1,small,muted);
  drawUiText(line.value.c_str(),r.x+12+labelW,y,normal,line.target>=0?accent:text);
  if(line.first)drawUiText(infoOriginName(line.origin),r.x+r.w-badgeW-9,y+1,small,originColor(line.origin));
  if(hover&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){result.action=InspectorAction::select;result.target=line.target;}
 }
 if(maxScroll>0){int track=capacity*lineH,bar=std::max(12,track*capacity/int(lines.size()));DrawRectangle(r.x+r.w-8,start,3,track,border);DrawRectangle(r.x+r.w-8,start+(track-bar)*state.scroll/maxScroll,3,bar,accent);}
 DrawLine(r.x+10,footer-4,r.x+r.w-10,footer-4,border);
 int bw=(r.w-24)/4;
 if(control({float(r.x+12),float(footer),float(bw-3),26},terrain?"Level (Z)":"Focus (Z)",mouse,small))result.action=InspectorAction::focus;
 if(control({float(r.x+12+bw),float(footer),float(bw-3),26},terrain||nearSurface?"Orbit (O)":"Approach",mouse,small))result.action=terrain||nearSurface?InspectorAction::orbit:InspectorAction::approach;
 if(control({float(r.x+12+bw*2),float(footer),float(bw-3),26},"Land (P)",mouse,small,false,info.landable))result.action=InspectorAction::land;
 if(control({float(r.x+12+bw*3),float(footer),float(bw-3),26},"Copy ID",mouse,small))SetClipboardText(info.id.c_str());
 return result;
}
}
