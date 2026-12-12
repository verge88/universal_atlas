#pragma once
#include "atlas/atmosphere.hpp"
#include "atlas/terrain.hpp"
#include "atlas/height_tiles.hpp"
#include "raylib.h"
namespace ua {
class PlanetShaders {
 Shader sky_{},ground_{},safeGround_{},safeSky_{},heightGround_{},safeHeightGround_{};
 bool displacement_=false,heightFailed_=false,safeHeightFailed_=false;
 bool safeSkyFailed_=false;
 bool safe_=true,advancedFailed_=false;
 Texture2D surfaceMap_{},materialColor_{},materialResponse_{};
 bool materialAttempted_=false;
 void prepareMaterials();
 std::filesystem::path surfacePages_;
 int loadedProfile_=-1;
 std::optional<std::uint32_t> loadedExoSeed_;
 std::filesystem::path loadedScience_;
 void loadSurface(int profile,const std::optional<ExoSurface>& model);
 public:
 ~PlanetShaders();
 PlanetShaders()=default;
 PlanetShaders(const PlanetShaders&)=delete;
 PlanetShaders& operator=(const PlanetShaders&)=delete;
 void init(bool compatibility,bool displacement=false);
 void update(const SurfaceCamera& camera,const PlanetEffects& effects);
 void sky();
 void bindMaterials(Material& material);
 Shader ground()const{return displacement_?(safe_?safeHeightGround_:heightGround_):(safe_?safeGround_:ground_);}
 bool displacement()const{return displacement_;}
 const std::filesystem::path& surfacePages()const{return surfacePages_;}
 void colorPatch(const std::optional<std::array<float,4>>& uv);
 void heightPatch(const HeightTile& tile,int slot);
 bool compatibility()const{return safe_;}
 Texture2D surfaceMap()const{return surfaceMap_;}
 void patch(Vec origin,Vec observer,double radius,double spacing=1e9);
};
}
