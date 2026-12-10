#pragma once
#include "raylib.h"
namespace ua {
class PlanetHdr {
 RenderTexture2D target_{};
 Shader post_{};
 int width_{},height_{};
 bool supported_=true;
 public:
 PlanetHdr()=default;
 ~PlanetHdr();
 PlanetHdr(const PlanetHdr&)=delete;
 PlanetHdr& operator=(const PlanetHdr&)=delete;
 bool begin(int w,int h);
 void end(double exposure,bool bloom,double threshold=1.5);
};
}
