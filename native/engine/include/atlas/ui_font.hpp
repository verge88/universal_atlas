#pragma once
#include "raylib.h"
#include <cstdlib>
#include <filesystem>
#include <vector>
namespace ua {
inline Font uiFont{};
inline void loadUiFont(){
 if(uiFont.texture.id)return;
 std::vector<std::filesystem::path> paths;
 if(const char* root=std::getenv("WINDIR"))paths.emplace_back(std::filesystem::path(root)/"Fonts"/"arial.ttf");
 paths.emplace_back("/System/Library/Fonts/Helvetica.ttc");
 paths.emplace_back("/System/Library/Fonts/Supplemental/Arial.ttf");
 paths.emplace_back("/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf");
 paths.emplace_back("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
 std::vector<int> glyphs;for(int i=32;i<256;++i)glyphs.push_back(i);for(int i=0x400;i<=0x52f;++i)glyphs.push_back(i);
 for(const auto& path:paths){
  std::error_code ec;if(!std::filesystem::is_regular_file(path,ec))continue;
  Font font=LoadFontEx(path.string().c_str(),48,glyphs.data(),int(glyphs.size()));
  if(font.texture.id&&font.texture.id!=GetFontDefault().texture.id){
   uiFont=font;SetTextureFilter(uiFont.texture,TEXTURE_FILTER_BILINEAR);TraceLog(LOG_INFO,"UI font: %s",path.string().c_str());return;
  }
 }
 TraceLog(LOG_WARNING,"Arial/Helvetica unavailable; using built-in font");
}
inline void unloadUiFont(){if(uiFont.texture.id)UnloadFont(uiFont);uiFont={};}
inline void drawUiText(const char* s,int x,int y,int size,Color c){
 if(!uiFont.texture.id){DrawText(s,x,y,size,c);return;}
 DrawTextEx(uiFont,s,{float(x),float(y)},float(size),0.f,c);
}
inline int measureUiText(const char* s,int size){
 return uiFont.texture.id?int(MeasureTextEx(uiFont,s,float(size),0.f).x+.5f):MeasureText(s,size);
}
}
