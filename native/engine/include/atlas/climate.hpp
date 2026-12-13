#pragma once
#include "atlas/core.hpp"
#include <array>
namespace ua {
struct ExoSurface;
struct ClimateStorm {Vec center{};double strength{};};
struct ClimateFrame {
 bool enabled=false,liquid=false;
 double meanK=250,declination=0,humidity=0,phase=0;
 Vec front{};
 std::array<ClimateStorm,3> storms{};
};
struct ClimateSample {
 double temperatureK{},humidity{},cloud{},rain{},snow{},fog{},wetness{},snowCover{};
 Vec wind{}; // tangent wind, metres per second
};
ClimateFrame exoClimate(const ExoSurface& model,double jd);
ClimateSample sampleClimate(const ClimateFrame& frame,Vec direction,double heightM=0);
}
