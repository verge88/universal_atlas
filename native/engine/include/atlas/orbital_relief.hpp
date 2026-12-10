#pragma once
#include "atlas/elevation.hpp"
#include "atlas/solar.hpp"
#include "raylib.h"
namespace ua {
// One native-resolution normalized radial height texture, shared by raster
// and path tracing. The CPU grid can be released after upload.
inline Texture2D loadOrbitalRelief(int id,double radiusM,double& lower,double& upper){
 lower=upper=0.;
 if((id!=4&&id!=moonId)||!(radiusM>0.))return {};
 auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"elevation";
 auto dem=id==4?ElevationGrid::loadMola(path/"mars-mola.img",false):ElevationGrid::loadLola(path/"moon-lola.img");
 if(!dem)return {};
 std::vector<float> data(dem->width()*dem->height());
 double lo=0.,hi=0.;
 for(std::size_t y=0;y<dem->height();++y)for(std::size_t x=0;x<dem->width();++x){
  double value=dem->metres(x,y)/radiusM;lo=std::min(lo,value);hi=std::max(hi,value);
  data[y*dem->width()+x]=float(value);
 }
 Image image{data.data(),int(dem->width()),int(dem->height()),1,PIXELFORMAT_UNCOMPRESSED_R32};
 auto texture=LoadTextureFromImage(image);
 if(texture.id){
  SetTextureWrap(texture,TEXTURE_WRAP_REPEAT);GenTextureMipmaps(&texture);
  SetTextureFilter(texture,texture.mipmaps>1?TEXTURE_FILTER_TRILINEAR:TEXTURE_FILTER_BILINEAR);
  lower=lo-1e-6;upper=hi+1e-6;
  TraceLog(LOG_INFO,"Orbital DEM body %d: %dx%d, %.0f to %.0f m",id,texture.width,texture.height,lo*radiusM,hi*radiusM);
 }
 return texture;
}
}
