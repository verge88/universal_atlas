#pragma once
#include "atlas/core.hpp"
#include "atlas/exo_surface.hpp"
#include "atlas/climate.hpp"
#include "atlas/lighting.hpp"
#include <array>
namespace ua {
struct Atmosphere {
 Vec rayleigh;
 double mie{},scaleR{},scaleM{},height{};
 bool clouds{},ocean{};
};
Atmosphere atmospherePreset(int kind);
Vec sunDirection(double angle);
double rayleighPhase(double mu);
double miePhase(double mu,double g=.76);
std::optional<std::array<double,2>> raySphere(Vec origin,Vec direction,double radius);
struct PlanetEffects {
 int profile=0;
 std::optional<ExoSurface> exoplanet;
 bool atmosphere=true,clouds=true,compositeSky=false,nightInspection=false;
 double sunAngle=.7,clock=0,exposure=0,waveTime=-1;
 double jitterX=0,jitterY=0;
 bool bloom=true,materialDetail=true,hdr=true,compatibility=true,gpuTerrain=true,virtualTextures=true;
 int textureCacheMiB=16;
 bool surfaceScatter=true;
 int scatterQuality=2;
 ClimateFrame climate;
 ClimateSample localWeather;
 Vec actualSun{};
 Vec magneticAxis{0,1,0};
 double auroraActivity=0,auroraTime=0;
 int auroraSamples=8,cloudSamples=12;
 Lighting lighting;
 bool pathTracing=false,pathReflected=true;
 int pathBounces=4;
 double pathScale=.5;
};
}
