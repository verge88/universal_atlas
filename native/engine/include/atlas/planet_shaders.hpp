#pragma once
#include "atlas/atmosphere.hpp"
#include "atlas/terrain.hpp"
#include "raylib.h"
namespace ua {
class PlanetShaders {
 Shader sky_{},ground_{},safeGround_{},safeSky_{};
 bool safeSkyFailed_=false;
 bool safe_=true,advancedFailed_=false;
 Texture2D surfaceMap_{};
 int loadedProfile_=-1;
 void loadSurface(int profile);
 public:
 ~PlanetShaders();
 PlanetShaders()=default;
 PlanetShaders(const PlanetShaders&)=delete;
 PlanetShaders& operator=(const PlanetShaders&)=delete;
 void init(bool compatibility);
 void update(const SurfaceCamera& camera,const PlanetEffects& effects);
 void sky();
 Shader ground()const{return safe_?safeGround_:ground_;}
 bool compatibility()const{return safe_;}
 Texture2D surfaceMap()const{return surfaceMap_;}
 void patch(Vec origin,Vec observer,double radius);
};
}
