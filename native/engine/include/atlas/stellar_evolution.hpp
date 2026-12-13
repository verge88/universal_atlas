#pragma once
#include "atlas/core.hpp"
#include <algorithm>
namespace ua {
// Illustrative tracks, not a stellar-structure solver. Age is normalized to
// each track, so the interactive explosion is never a prediction for a catalog star.
enum class EvolutionStage {mainSequence,giant,explosion,remnant};
struct EvolutionSample {
 EvolutionStage stage;
 double radiusSolar,temperatureK,luminositySolar,shellRadius,pulse;
 bool neutronStar,blackHole;
};
inline double evolutionSmooth(double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);}
inline double mainSequenceLifetimeGyr(double mass){
 return 10.*std::pow(std::clamp(mass,.5,30.),-2.5);
}
inline EvolutionSample stellarEvolution(double mass,double age){
 mass=std::clamp(mass,.5,30.);age=std::clamp(age,0.,1.);
 double r=std::pow(mass,.8),temp=5772.*std::pow(mass,.45);
 double g=evolutionSmooth((age-.68)/.17),late=evolutionSmooth((age-.86)/.10);
 bool massive=mass>=8.,bh=mass>=25.;
 EvolutionStage stage=age<.68?EvolutionStage::mainSequence:age<.85?EvolutionStage::giant:
  massive&&age<.90?EvolutionStage::explosion:EvolutionStage::remnant;
 r*=1.+g*(massive?28.:60.);temp=std::lerp(temp,3600.,g);
 double shell=0.,pulse=0.;bool ns=false,hole=false;
 if(stage==EvolutionStage::explosion){
  double q=(age-.85)/.05;shell=.25+1.25*q;pulse=std::exp(-q*5.);
 }else if(stage==EvolutionStage::remnant){
  shell=massive?1.5+3.*late:.2+2.*late;
  if(massive){ns=!bh;hole=bh;r=bh?0.:.000018;temp=bh?0.:1e6*std::lerp(1.,.35,late);}
  else{r=.012;temp=std::lerp(100000.,12000.,late);}
 }
 double lum=r*r*std::pow(temp/5772.,4.);
 if(stage==EvolutionStage::explosion)lum=std::max(lum,1e8*pulse);
 return {stage,r,temp,lum,shell,pulse,ns,hole};
}
inline const char* evolutionStageName(EvolutionStage stage){
 switch(stage){case EvolutionStage::mainSequence:return "Main sequence";case EvolutionStage::giant:return "Giant / supergiant";case EvolutionStage::explosion:return "Core-collapse supernova";default:return "Remnant";}
}
// Analytic helical test-particle motion in a locally uniform field. No
// claim of self-consistent plasma dynamics or dimensional particle velocity.
inline Vec chargedParticleOffset(double phase,double pitch,double gyroradius){
 return {gyroradius*std::cos(phase),pitch*phase,gyroradius*std::sin(phase)};
}
}
