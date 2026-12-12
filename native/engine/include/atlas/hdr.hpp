#pragma once
#include "raylib.h"
#include "atlas/temporal.hpp"
#include <array>
namespace ua {
class PlanetHdr {
 RenderTexture2D target_{};
 Shader post_{},downsample_{},temporalShader_{};
 std::array<RenderTexture2D,2> historyTargets_{};
 TemporalHistory history_;
 int historyFront_=0;
 bool temporalSupported_=true,temporalPending_=false,spatialPending_=false;
 bool prepareHistory();
 void releaseHistory() noexcept;
 Texture2D resolveHistory();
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
 std::array<double,2> temporal(TemporalKey key,bool accumulate,bool enabled=true);
 void invalidateTemporal(){history_.reset();temporalPending_=false;}
 unsigned temporalFrames()const{return history_.frames;}
 void end(double exposure,bool bloom,double threshold=1.5,double opacity=1.);
};
}
