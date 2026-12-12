#pragma once
#include "raylib.h"
#include <array>
namespace ua {
class PlanetHdr {
 RenderTexture2D target_{};
 Shader post_{},downsample_{};
 Texture2D colorLut_{};
 std::array<RenderTexture2D,3> bloomLevels_{};
 bool pyramidSupported_=true;
 bool prepareBloom();
 void releaseBloom() noexcept;
 int width_{},height_{};
 bool supported_=true;
 public:
 PlanetHdr()=default;
 ~PlanetHdr();
 PlanetHdr(const PlanetHdr&)=delete;
 PlanetHdr& operator=(const PlanetHdr&)=delete;
 bool begin(int w,int h);
 void end(double exposure,bool bloom,double threshold=1.5,double opacity=1.);
};
}
