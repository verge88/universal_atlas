#include "atlas/terrain_gpu.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <stdexcept>
#include <cstring>
#include <limits>
#include <type_traits>
namespace ua {
namespace {
void applyJitter(const PlanetEffects& e){
 if(e.jitterX==0.&&e.jitterY==0.)return;
 Matrix projection=rlGetMatrixProjection();
 projection.m8+=float(2.*e.jitterX/std::max(1,GetRenderWidth()));
 projection.m9+=float(2.*e.jitterY/std::max(1,GetRenderHeight()));
 rlSetMatrixProjection(projection);
}
}
TerrainGpu::~TerrainGpu(){try{worker_.drain();}catch(...){}reset();}
void TerrainGpu::reset(){cpuColors_.reset();vegetation_.reset();height_.reset();gpuActive_=false;++revision_;path_.invalidate();pathActive_=false;worker_.drain();activeTiles_.clear();for(auto& [id,p]:cache_)UnloadMesh(p.mesh);cache_.clear();if(ready_){material_.maps[MATERIAL_MAP_ROUGHNESS].texture={};material_.maps[MATERIAL_MAP_OCCLUSION].texture={};material_.maps[MATERIAL_MAP_ALBEDO].texture.id=rlGetTextureIdDefault();material_.shader.id=rlGetShaderIdDefault();material_.shader.locs=rlGetShaderLocsDefault();UnloadMaterial(material_);}ready_=false;active_=0;}
void TerrainGpu::upload(std::uint64_t id,const SurfaceMesh& data){
 Mesh mesh{};mesh.vertexCount=int(data.positions.size()/3);mesh.triangleCount=int(data.indices.size()/3);
 auto copy=[](const auto& a){using T=typename std::decay_t<decltype(a)>::value_type;auto* p=static_cast<T*>(MemAlloc(a.size()*sizeof(T)));std::memcpy(p,a.data(),a.size()*sizeof(T));return p;};
 mesh.vertices=copy(data.positions);mesh.normals=copy(data.normals);mesh.texcoords=copy(data.texcoords);mesh.colors=copy(data.colors);mesh.indices=copy(data.indices);
 UploadMesh(&mesh,false);cache_.emplace(id,Patch{mesh,data.origin,frame_});
}
void TerrainGpu::draw(const SurfaceCamera& cam,std::size_t budget,const PlanetEffects& effects){
 if(!ready_||cam.seed!=seed_||cam.radiusM!=radius_||cam.ocean!=ocean_||cam.dem!=dem_){reset();seed_=cam.seed;radius_=cam.radiusM;ocean_=cam.ocean;dem_=cam.dem;material_=LoadMaterialDefault();ready_=true;}
 gpuActive_=false;pathActive_=false;
 if(effects.gpuTerrain&&!effects.pathTracing){
  shaders_.update(cam,effects);
  if(shaders_.displacement()&&height_.prepare(cam,budget)){
   if(cpuColors_.texture().id)cpuColors_.reset();
   gpuActive_=true;path_.invalidate();active_=height_.active();
   height_.prepareColor(effects.virtualTextures?shaders_.surfacePages():std::filesystem::path{},effects.textureCacheMiB,cam,effects.virtualTextures?effects.exoplanet:std::nullopt,effects.scatterQuality);
   double alt=std::max(2.,cam.altitude()),scale=1./std::max(1.,alt/1000.);
   auto f=cam.forward(),up=cam.viewUp();Camera3D c{};c.target={float(f.x),float(f.y),float(f.z)};c.up={float(up.x),float(up.y),float(up.z)};c.fovy=60;c.projection=CAMERA_PERSPECTIVE;
   double nearPlane=std::max(.05,alt*scale*.0005),farPlane=(cam.position.length()+radius_*1.01)*scale;
   material_.shader=shaders_.ground();shaders_.bindMaterials(material_);auto map=shaders_.surfaceMap();
   material_.maps[MATERIAL_MAP_ALBEDO].texture=map.id?map:Texture2D{rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
   shaders_.sky();rlSetClipPlanes(nearPlane,farPlane);BeginMode3D(c);applyJitter(effects);
   height_.render(cam,scale,material_,shaders_);vegetation_.draw(cam,scale,effects);EndMode3D();rlSetClipPlanes(.01,1000.);return;
  }
 }
 if(effects.compatibility&&!effects.pathTracing)budget=std::min<std::size_t>(budget,48);
 ++frame_;
 auto tiles=terrainTiles(cam.position/cam.radiusM,budget,.10,20,cam.seed,cam.ocean,cam.dem.get(),cam.radiusM);
 // The six roots are generated once synchronously, providing a complete fallback.
 if(activeTiles_.empty()){
  activeTiles_=terrainTiles({0,0,30},6);++revision_;
  for(auto t:activeTiles_)upload(t.id,buildPatch(t,radius_,seed_,12,ocean_,dem_.get()));
 }
 if(auto batch=worker_.poll())for(auto& p:*batch)if(!cache_.contains(p.id))upload(p.id,p.mesh);
 std::vector<Tile> missing;for(auto t:tiles)if(!cache_.contains(t.id))missing.push_back(t);
 if(missing.empty()){if(activeTiles_.size()!=tiles.size()||!std::equal(activeTiles_.begin(),activeTiles_.end(),tiles.begin(),[](auto a,auto b){return a.id==b.id;}))++revision_;activeTiles_=tiles;}
 else if(!worker_.busy()){if(missing.size()>8)missing.resize(8);worker_.start(std::move(missing),radius_,seed_,ocean_,dem_);}
 // Protect both the visible frontier and currently requested frontier from eviction.
 for(auto t:activeTiles_)cache_.at(t.id).used=frame_;
 for(auto t:tiles)if(cache_.contains(t.id))cache_.at(t.id).used=frame_;
 active_=activeTiles_.size();
 while(cache_.size()>600){auto oldest=cache_.end();for(auto it=cache_.begin();it!=cache_.end();++it)if(it->second.used!=frame_&&(oldest==cache_.end()||it->second.used<oldest->second.used))oldest=it;
  if(oldest==cache_.end())break;UnloadMesh(oldest->second.mesh);cache_.erase(oldest);
 }
 // Camera at local origin, double subtraction before GPU float conversion. Scale render units with altitude.
 double alt=std::max(2.,cam.altitude()),scale=1./std::max(1.,alt/1000.);
 auto f=cam.forward(),up=cam.viewUp();
 Camera3D c{};c.position={0,0,0};c.target={float(f.x),float(f.y),float(f.z)};c.up={float(up.x),float(up.y),float(up.z)};c.fovy=60;c.projection=CAMERA_PERSPECTIVE;
 const double nearPlane=std::max(.05,alt*scale*.0005),farPlane=(cam.position.length()+radius_*1.01)*scale;
 auto cpuEffects=effects;cpuEffects.gpuTerrain=false;shaders_.update(cam,cpuEffects);material_.shader=shaders_.ground();
 // A default material silently replaces observational color with vertex tint.
 // Let the caller retain the orbital globe if the surface shader fails.
 if(effects.compositeSky&&effects.profile>0&&effects.profile<=14&&material_.shader.id==rlGetShaderIdDefault())throw std::runtime_error("Solar surface shader unavailable");
 shaders_.bindMaterials(material_);
 auto map=shaders_.surfaceMap();if(map.id&&material_.shader.id!=rlGetShaderIdDefault())material_.maps[MATERIAL_MAP_ALBEDO].texture=map;
 else material_.maps[MATERIAL_MAP_ALBEDO].texture={rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
 if(effects.virtualTextures&&effects.exoplanet)cpuColors_.prepareModel(*effects.exoplanet,effects.scatterQuality,effects.textureCacheMiB,cam.position/cam.radiusM,activeTiles_);
 else if(effects.virtualTextures&&!effects.pathTracing&&!shaders_.surfacePages().empty())cpuColors_.prepare(shaders_.surfacePages(),effects.textureCacheMiB,cam,activeTiles_);
 else if(cpuColors_.texture().id)cpuColors_.reset();
 shaders_.sky();
 pathActive_=false;
 if(effects.pathTracing){
  try{
   if(path_.needsGeometry(cam,revision_)){
    std::vector<TraceTriangle> tris;tris.reserve(activeTiles_.size()*384);
    for(const auto& t:activeTiles_){const auto& patch=cache_.at(t.id);const auto& mesh=patch.mesh;Vec origin=patch.origin-cam.position;
     auto pos=[&](int i){return origin+Vec{mesh.vertices[3*i],mesh.vertices[3*i+1],mesh.vertices[3*i+2]};};
     auto normal=[&](int i){return Vec{mesh.normals[3*i],mesh.normals[3*i+1],mesh.normals[3*i+2]};};
     auto col=[&](int i){return Vec{mesh.colors[4*i]/255.,mesh.colors[4*i+1]/255.,mesh.colors[4*i+2]/255.};};
     for(int j=0;j<mesh.triangleCount;++j){int a=mesh.indices[3*j],b=mesh.indices[3*j+1],c=mesh.indices[3*j+2];tris.push_back({pos(a),pos(b),pos(c),normal(a),normal(b),normal(c),(col(a)+col(b)+col(c))/3.,mesh.colors[4*a+3]<128&&mesh.colors[4*b+3]<128&&mesh.colors[4*c+3]<128});}
    }
    path_.geometry(std::move(tris),cam.position,revision_);
   }
   pathActive_=path_.draw(cam,effects,map,&cpuColors_);
   if(pathActive_){vegetation_.reset();return;}
  }catch(const std::exception& e){TraceLog(LOG_WARNING,"Terrain path fallback: %s",e.what());}
 }else path_.invalidate();
 if(material_.shader.id==rlGetShaderIdDefault()&&cpuColors_.texture().id)cpuColors_.reset();
 auto oldNormal=material_.maps[MATERIAL_MAP_NORMAL].texture;
 material_.maps[MATERIAL_MAP_NORMAL].texture=cpuColors_.texture();
 rlSetClipPlanes(nearPlane,farPlane);
 BeginMode3D(c);applyJitter(effects);
 for(const auto& t:activeTiles_){const auto& p=cache_.at(t.id);Vec d=(p.origin-cam.position)*scale;
  Matrix transform=MatrixIdentity();transform.m0=transform.m5=transform.m10=float(scale);transform.m12=float(d.x);transform.m13=float(d.y);transform.m14=float(d.z);shaders_.patch(p.origin,cam.position,radius_,t.size*radius_/12.);shaders_.colorPatch(cpuColors_.lookup(t,cpuColors_.modelPages()?-1.:std::log2(std::max(1.,double(map.width)/512.))));DrawMesh(p.mesh,material_,transform);
 }
 vegetation_.draw(cam,scale,effects);
 EndMode3D();material_.maps[MATERIAL_MAP_NORMAL].texture=oldNormal;rlSetClipPlanes(.01,1000.);
}
}
