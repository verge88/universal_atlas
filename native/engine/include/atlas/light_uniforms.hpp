#pragma once
#include "atlas/lighting.hpp"
#include "raylib.h"
namespace ua {
inline void setLightUniforms(Shader s,const Lighting& l,double ev=0){
 float flux=float(l.solar*l.visible),gain=float(l.gain*std::exp2(ev));
 float dirs[12]{},rgb[12]{};
 for(int i=0;i<4;++i){auto d=l.extra[i].direction,c=l.extra[i].rgb;dirs[3*i]=float(d.x);dirs[3*i+1]=float(d.y);dirs[3*i+2]=float(d.z);rgb[3*i]=float(c.x);rgb[3*i+1]=float(c.y);rgb[3*i+2]=float(c.z);}
 auto set=[&](const char* n,const void* p,int type,int count){int loc=GetShaderLocation(s,n);if(loc>=0)SetShaderValueV(s,loc,p,type,count);};
 set("solarFlux",&flux,SHADER_UNIFORM_FLOAT,1);set("lightGain",&gain,SHADER_UNIFORM_FLOAT,1);
 set("extraDir[0]",dirs,SHADER_UNIFORM_VEC3,4);set("extraRgb[0]",rgb,SHADER_UNIFORM_VEC3,4);
}
}
