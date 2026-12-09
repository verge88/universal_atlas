#include "atlas/terrain_gpu.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>
namespace ua {
TerrainGpu::~TerrainGpu(){reset();}
void TerrainGpu::reset(){for(auto& [id,p]:cache_)UnloadMesh(p.mesh);cache_.clear();if(ready_){material_.shader.id=rlGetShaderIdDefault();material_.shader.locs=rlGetShaderLocsDefault();UnloadMaterial(material_);}ready_=false;active_=0;}
void TerrainGpu::draw(const SurfaceCamera& cam,std::size_t budget,const PlanetEffects& effects){
 if(!ready_||cam.seed!=seed_||cam.radiusM!=radius_||cam.ocean!=ocean_){reset();seed_=cam.seed;radius_=cam.radiusM;ocean_=cam.ocean;shaders_.init();material_=LoadMaterialDefault();material_.shader=shaders_.ground();ready_=true;}
 ++frame_;
 auto tiles=terrainTiles(cam.position/cam.radiusM,budget,.28,19,cam.seed,cam.ocean);
 for(const auto& t:tiles){
  if(!cache_.contains(t.id)){
   auto data=buildPatch(t,radius_,seed_,12,ocean_);Mesh mesh{};mesh.vertexCount=int(data.positions.size()/3);mesh.triangleCount=int(data.indices.size()/3);
   auto copy=[](const auto& a){using T=typename std::decay_t<decltype(a)>::value_type;auto* p=static_cast<T*>(MemAlloc(a.size()*sizeof(T)));std::memcpy(p,a.data(),a.size()*sizeof(T));return p;};
   mesh.vertices=copy(data.positions);mesh.normals=copy(data.normals);mesh.colors=copy(data.colors);mesh.indices=copy(data.indices);
   UploadMesh(&mesh,false);cache_.emplace(t.id,Patch{mesh,data.origin,frame_});
  }
  cache_.at(t.id).used=frame_;
 }
 active_=tiles.size();
 while(cache_.size()>320){auto oldest=cache_.end();for(auto it=cache_.begin();it!=cache_.end();++it)if(it->second.used!=frame_&&(oldest==cache_.end()||it->second.used<oldest->second.used))oldest=it;
  if(oldest==cache_.end())break;UnloadMesh(oldest->second.mesh);cache_.erase(oldest);
 }
 // Camera at local origin, double subtraction before GPU float conversion. Scale render units with altitude.
 double alt=std::max(2.,cam.altitude()),scale=1./std::max(1.,alt/1000.);
 auto f=cam.forward(),up=cam.viewUp();
 Camera3D c{};c.position={0,0,0};c.target={float(f.x),float(f.y),float(f.z)};c.up={float(up.x),float(up.y),float(up.z)};c.fovy=60;c.projection=CAMERA_PERSPECTIVE;
 const double nearPlane=std::max(.05,alt*scale*.0005),farPlane=(cam.position.length()+radius_*1.01)*scale;
 shaders_.update(cam,effects);shaders_.sky();
 rlSetClipPlanes(nearPlane,farPlane);
 BeginMode3D(c);
 for(const auto& t:tiles){const auto& p=cache_.at(t.id);Vec d=(p.origin-cam.position)*scale;
  Matrix transform=MatrixIdentity();transform.m0=transform.m5=transform.m10=float(scale);transform.m12=float(d.x);transform.m13=float(d.y);transform.m14=float(d.z);shaders_.patch(p.origin,radius_);DrawMesh(p.mesh,material_,transform);
 }
 EndMode3D();rlSetClipPlanes(.01,1000.);
}
}
