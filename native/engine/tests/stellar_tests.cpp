#include "atlas/stellar.hpp"
#include "atlas/stellar_surface.hpp"
#include "atlas/stellar_evolution.hpp"
#include "atlas/lighting.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{
 auto low=stellarEvolution(1.,.95),massive=stellarEvolution(12.,.95),veryMassive=stellarEvolution(28.,.95);
 check(low.stage==EvolutionStage::remnant&&!low.neutronStar&&!low.blackHole,"white dwarf track");
 check(massive.neutronStar&&!massive.blackHole&&veryMassive.blackHole,"compact remnant tracks");
 check(stellarEvolution(12.,.87).stage==EvolutionStage::explosion,"supernova stage");
 check(stellarEvolution(1.,.78).radiusSolar>stellarEvolution(1.,.2).radiusSolar,"giant expansion");
 check(mainSequenceLifetimeGyr(12.)<mainSequenceLifetimeGyr(1.),"mass lifetime ordering");
 auto particle=chargedParticleOffset(2.,.2,.1);
 check(std::abs(std::hypot(particle.x,particle.z)-.1)<1e-12&&particle.y==.4,"helical particle invariant");
 for(double mass:{1.,12.,28.})for(int i=0;i<=100;++i){
  auto state=stellarEvolution(mass,double(i)/100.);
  check(std::isfinite(state.luminositySolar)&&state.radiusSolar>=0.&&state.temperatureK>=0.,"bounded evolutionary tracks");
 }
 check(std::abs(bvTemperature(.65)-5772)<30,"solar color temperature");
 check(bvTemperature(0)>bvTemperature(1.5),"temperature order");
 auto hot=stellarColor(15000),cool=stellarColor(3000);check(hot.z>hot.x&&cool.x>cool.z,"spectral color");
 Object sun;sun.id="Sun";sun.luminositySolar=1;check(std::abs(estimatedRadiusPc(sun)*pcAu*auKm-solarRadiusKm)<1e-6,"Sun radius");
 Object o;o.kind=Kind::star;o.colorIndex=.65;o.luminositySolar=4;o.absoluteMagnitude=5;
 check(estimatedRadiusPc(o)>1.9*estimatedRadiusPc(sun)&&estimatedRadiusPc(o)<2.1*estimatedRadiusPc(sun),"estimated radius");
 check(std::abs(apparentMagnitudeAt(5,100)-10)<1e-12,"distance modulus");
 check(std::abs(visualFluxRatio(5)-.01)<1e-12,"magnitude flux");
 check(std::abs(stellarGlareFluxAtOnePc(4.)/100.-1.6*visualFluxRatio(-6.))<1e-10,"glare magnitude reference");
 check(stellarGlareFluxAtOnePc(99.)==0.,"unknown magnitude cannot cause large glare");
 check(stellarGlareStrength(1199.,0.,1.)==0.&&stellarGlareStrength(19200.,0.,1.)>.20,"glare threshold");
 check(stellarGlareStrength(10000.,0.,1.)>0.&&stellarGlareStrength(10000.,0.,1.)<stellarGlareStrength(19200.,0.,1.),"continuous glare transition");
 double unresolved=stellarGlareStrength(100000.,18.,1.);
 check(stellarGlareStrength(100000.,80.,1.)==0.&&std::abs(stellarGlareStrength(100000.,49.,1.)-.5*unresolved)<1e-12,"resolved photosphere glare fade");
 double halfAu=.5/pcAu,solarPx=solarRadiusKm/(auKm*.5)*480/(2*std::tan(pi/6));
 check(stellarGlareStrength(stellarExposedFlux(stellarGlareFluxAtOnePc(4.83),halfAu*halfAu,-6.),solarPx,.65)>.45,"nearby Sun survives exposure and contrast");
 auto solarFlux=[](double au,double ev){double dist=au/pcAu;return stellarExposedFlux(stellarGlareFluxAtOnePc(4.83),dist*dist,ev);};
 check(std::abs(solarFlux(1.,0.)/solarFlux(2.,0.)-4.)<1e-12,"uncapped inverse square glare flux");
 check(std::abs(solarFlux(4.322,1.)/solarFlux(4.322,0.)-2.)<1e-12,"exposure doubles optical flux");
 double previous=2.;
 for(double au:{.5,1.,2.,4.322,10.,30.,100.,1000.}){
  double strength=stellarGlareStrength(solarFlux(au,0.),0.,1.);
  check(strength<previous&&strength>0.,"glare amplitude decreases with distance");
  previous=strength;
 }
 check(stellarGlareExtent(stellarGlareStrength(solarFlux(4.322,0.),0.,1.),1080)>1.3*stellarGlareExtent(stellarGlareStrength(solarFlux(30.,0.),0.,1.),1080),"glare radius changes with distance");
 check(stellarPointEnergy(1.)==1.&&stellarPointEnergy(24.)==24.&&stellarPointEnergy(1e15)<=96.,"compact point energy bound");
 check(stellarPointWindow(.7)==1.&&stellarPointWindow(.9)>0.&&stellarPointWindow(1.)==0.&&stellarPointWindow(1.414)==0.,"round point sprite support");
 check(stellarDiscVisibility(.01,.02,0.)==0.&&std::abs(stellarDiscVisibility(.02,.01,0.)-.75)<1e-12&&stellarDiscVisibility(.01,.02,.04)==1.,"solar occultation bounds");
 check(stellarDiscVisibility(.01,.01,.01)>0.&&stellarDiscVisibility(.01,.01,.01)<1.,"partial solar occultation");
 check(std::abs(stellarGlareExtent(1.,1080)-864.)<1e-9&&stellarGlareExtent(.25,1080)<stellarGlareExtent(1.,1080)&&stellarGlareExtent(2.,1080)<=.98*1080,"bounded screen glare footprint");
 check(std::abs(stellarIrradiance(1,1/pcAu)-1361)<1e-9,"solar flux reference");
 check(std::abs(stellarIrradiance(1,2/pcAu)-340.25)<1e-9,"inverse square");
 Object unknown;unknown.gaiaColor=1.;check(estimatedRadiusPc(unknown)==0&&stellarTemperature(unknown)==0,"no invented radius");
 auto tint=stellarEmissionTint(o);check(std::abs(.2126*tint.x+.7152*tint.y+.0722*tint.z-1)<1e-12,"normalized emission");
 check(std::abs(stellarFocusDistance(1e-7)/1e-7-150)<1e-10,"star focus distance");
 check(2000/(2*std::tan(pi/6)*150)<resolvedStarPixels,"focus remains unresolved at 2000p");
 check(stellarFocusDistance(0)==2.,"unknown radius focus");
 Camera view;view.lookAt({0,0,1});
 if(!resolvedStellarVisible(view,{0,0,4},1,720,480)||resolvedStellarVisible(view,{0,0,100},1,720,480)||resolvedStellarVisible(view,{100,0,4},1,720,480)||resolvedStellarVisible(view,{0,0,.5},1,720,480))throw std::runtime_error("stellar inspection visibility");
 // A camera inside the corona can look toward or away from the photosphere.
 auto inward=stellarPlasmaSegment({0,0,1.5},{0,0,-1},2.4);
 auto outward=stellarPlasmaSegment({0,0,1.5},{0,0,1},2.4);
 check(inward&&std::abs(inward->end-.5)<1e-12&&inward->start==0.,"inward ray clips opaque photosphere");
 check(outward&&std::abs(outward->end-.9)<1e-12&&outward->start==0.,"outward ray exits wind shell");
 check(!stellarPlasmaSegment({0,0,3},{0,0,1},2.4),"outside ray misses shell");
 check(!stellarPlasmaSegment({0,0,.9},{0,0,1},2.4),"no interior photosphere rendering");
 check(stellarPlasmaSamples(0)==4&&stellarPlasmaSamples(2)==12&&stellarPlasmaSamples(9)==12,"adaptive plasma budget");
 auto earth=planetMagnetosphere(3);
 check(earth.strength>0.&&planetMagnetosphere(4).strength==0.,"planetary dipole profiles");
 Vec day=magnetospherePoint({0,1,0},{1,0,0},0.,pi/2,3.,1.);
 Vec tail=magnetospherePoint({0,1,0},{1,0,0},pi,pi/2,3.,1.);
 check(day.length()<3.&&tail.length()>3.,"dayside compression and tail extension");
 check(solarWindActivity(1.,2.,0.)==0.&&solarWindActivity(1.,2.,1.)>solarWindActivity(10.,2.,1.),"solar wind attenuation");
 // Wind shell is bounded, continuous, outward-advected and display-only.
 check(stellarWindDensity(1.)==0.&&stellarWindDensity(windInnerRadius)==0.&&stellarWindDensity(windOuterRadius)==0.,"wind shell bounds");
 check(stellarWindDensity(1.6)>stellarWindDensity(2.2)&&stellarWindDensity(1.6)>0.,"wind radial attenuation");
 check(stellarWindSpeed(2.2)>stellarWindSpeed(1.3),"outward acceleration");
 check(stellarWindPhase(2.2,4.)<stellarWindPhase(1.5,4.),"retarded launch phase");
 auto windPoint=stellarWindPoint(.4,.8,2.,1.);
 check(std::abs(windPoint.length()-2.)<1e-12,"wind tracer radius");
 check((windPoint-stellarWindPoint(.4,.8,2.,2.)).length()>.01,"wind spiral twist");
 for(int i=0;i<=200;++i){
  double r=1.+i*.01,d=stellarWindDensity(r);
  check(std::isfinite(d)&&d>=0.&&d<=1.,"wind density finite");
 }
 // Illustrative profiles are continuous and do not invent catalog properties.
 auto solarProfile=stellarVisualProfile(sun);
 Object giant;giant.colorIndex=1.5;giant.luminositySolar=1000.;
 Object compact;compact.colorIndex=-.25;compact.luminositySolar=.002;
 auto gp=stellarVisualProfile(giant),cp=stellarVisualProfile(compact);
 check(gp.cellScale<solarProfile.cellScale&&gp.rotation<solarProfile.rotation,"large cool star profile");
 check(cp.cellScale>solarProfile.cellScale&&cp.rotation>solarProfile.rotation&&cp.magnetic<solarProfile.magnetic,"compact hot star profile");
 check(stellarVisualProfile(unknown).rotation==1.,"unknown profile neutral");
 check(stellarFlareEnvelope(0.)==0.&&stellarFlareEnvelope(.045)>.99&&stellarFlareEnvelope(.5)==0.,"flare rise and decay");
 check(stellarEjectionOpacity(.0)==0.&&stellarEjectionOpacity(.1)>.99&&stellarEjectionOpacity(.5)==0.,"ejection opacity envelope");
 auto initialLoop=stellarProminence(123u,0,0.);
 auto expanded=stellarEjection(initialLoop,.3);
 check(expanded.height>initialLoop.height&&expanded.span>initialLoop.span&&expanded.height<.65,"bounded ejection expansion");
 check(std::abs(stellarFlareEnvelope(.1)-stellarFlareEnvelope(1.1))<1e-12,"repeatable flare phase");
 check(stellarInspectionExposure(10.,1080.,1.)==0.&&stellarInspectionExposure(400.,1080.,2.)<-.5,"inspection exposure");
 check(stellarInspectionExposure(400.,1080.,2.)>=-1.5,"bounded exposure");
 // Display-only limb law and LOD are bounded, continuous and independent of photometry.
 for(double warm:{0.,.5,1.}){
  check(stellarLimbDarkening(1.,warm)==1.,"unit disk center");
  double edge=stellarLimbDarkening(0.,warm);
  check(edge>.20&&edge<.41&&stellarLimbDarkening(.5,warm)>edge,"quadratic limb falloff");
 }
 check(stellarLimbDarkening(0.,1.)<stellarLimbDarkening(0.,0.),"temperature tint limb variation");
 check(stellarDetailWeight(24.,1.,65.,180.)==0.&&stellarDetailWeight(180.,1.,65.,180.)==1.,"LOD endpoints");
 check(stellarDetailWeight(120.,.3,65.,180.)<stellarDetailWeight(120.,1.,65.,180.),"limb suppresses unresolved detail");
 check(stellarFaculaBoost(0.)>stellarFaculaBoost(1.),"limb facula contrast");
 // Third-party isotropic noise and display radiance stay finite and deterministic.
 check(stellarSurfaceResolution(180.,2)==256&&stellarSurfaceResolution(690.,2)==768,"native-sized CPU photosphere");
 check(stellarSurfaceResolution(4000.,0)==384&&stellarSurfaceResolution(4000.,1)==1024&&stellarSurfaceResolution(4000.,2)==2048,"bounded quality budgets");
 double farResolution=stellarLocalRadius({0,0,1},{0,0,-1},2.,800.);
 double closeResolution=stellarLocalRadius({0,0,1},{0,0,-1},.02,800.);
 check(std::abs(farResolution-400.)<1e-8&&closeResolution>farResolution*90.,"near-surface resolution grows with approach");
 check(stellarLocalRadius({0,0,1},{0,0,-1},.02,800.,2.,2.)<closeResolution*.51,"CPU texture footprint");
 check(stellarLocalRadius({0,0,1},{.8,0,-.6},.02,800.)<closeResolution,"oblique surface footprint");
 check(stellarMaxDetailFrequency>=10.*672.&&stellarFootprintWeight(400.,8192.)==0.&&stellarFootprintWeight(40000.,8192.)==1.,"tenfold high-frequency budget");
 check(stellarFrequencyWeight(100.,168.,1.)==0.&&stellarFrequencyWeight(800.,168.,1.)==1.,"frequency resolved by pixels");
 check(stellarFrequencyWeight(600.,168.,.2)<stellarFrequencyWeight(600.,168.,1.),"limb antialiasing");
 check(stellarGranulationContrast(16000.)<stellarGranulationContrast(5772.),"hot star lower surface contrast");
 check(stellarDisplayRadiance(16000.)>stellarDisplayRadiance(5772.),"hot star display radiance");
 for(int i=0;i<64;++i){
  Vec p{.31*i,.23*i,-.12*i};
  double n=surfaceNoise(p,42u),edge=stellarCellEdge(p,42u);
  check(n>=0.&&n<=1.&&std::isfinite(edge)&&edge>=0.,"third party noise bounds");
  check(n==surfaceNoise(p,42u)&&edge==stellarCellEdge(p,42u),"third party noise deterministic");
 }
 // CPU fallback math is tested even when a hosted Windows runner lacks GL.
 Object fixture;fixture.id="animation-test";auto seed=stellarSeed(fixture);
 std::size_t changed=0,distinct=0,active=0,microChanged=0;
 for(int y=0;y<24;++y)for(int x=0;x<48;++x){
  double latitude=pi*(double(y)/23.-.5),longitude=2*pi*x/48.;
  Vec n{std::cos(latitude)*std::cos(longitude),std::sin(latitude),std::cos(latitude)*std::sin(longitude)};
  auto a=compatibilityPhotosphere(n,seed,0.,1.,1.);
  auto b=compatibilityPhotosphere(n,seed,0.,1.,1.);
  auto c=compatibilityPhotosphere(n,seed,2.4,1.,1.);
  auto d=compatibilityPhotosphere(n,seed+1,0.,1.,1.);
  auto e=compatibilityPhotosphere(n,seed,0.,1.,0.);
  check(a.heat==b.heat&&a.lane==b.lane,"frozen photosphere deterministic");
  check(std::isfinite(a.heat)&&a.heat>=.17&&a.heat<=1.55&&a.lane>=0&&a.lane<=1,"visual surface range");
  auto micro=compatibilityPhotosphere(n,seed,0.,1.,1.,1.,1.);
  check(std::isfinite(micro.heat)&&micro.heat>=.17&&micro.heat<=1.55,"subgranular heat bounded");
  microChanged+=std::abs(a.heat-micro.heat)>.005;
  changed+=std::abs(a.heat-c.heat)>.025;distinct+=std::abs(a.heat-d.heat)>.025;active+=std::abs(a.heat-e.heat)>.005;
 }
 check(changed>200&&distinct>200&&active>30,"time, identity and activity affect surface");
 check(microChanged>100,"resolved subgranular structure");
 auto face=compatibilitySphereHit({0,0,3},{0,0,1},.02);
 check(face&&face->coverage==1&&face->mu==1&&face->normal.z==-1,"opaque center");
 auto edge=compatibilitySphereHit({0,0,3},Vec{1./3.,0,std::sqrt(8./9.)},.02);
 check(edge&&std::abs(edge->coverage-.5)<1e-8,"antialiased tangent");
 check(!compatibilitySphereHit({0,0,3},{1,0,0},.02),"empty background");
 auto inside=compatibilitySphereHit({0,0,3},Vec{.15,0,1}.unit(),.02);
 check(inside&&inside->coverage==1&&inside->mu<1,"perspective limb");
 check(stellarSpotMask(.60)==0&&stellarSpotMask(.95)==1&&stellarSpotMask(.75)>0&&stellarSpotMask(.75)<stellarSpotMask(.85),"umbra/penumbra mask");
 // Bounded convective maps, continuous time and traveling loop emission.
 Vec n0=Vec{.2,.7,.5}.unit();
 auto conv=stellarConvection(n0,1.2,1.,.7);
 check(std::abs(conv.length()-1.)<1e-12&&(conv-n0).length()<.04,"bounded tangent convection");
 check((conv-stellarConvection(n0,1.2,1.,.7)).length()==0.,"paused convection");
 check((conv-stellarConvection(n0,1.201,1.,.7)).length()<.001,"smooth convection time");
 check(std::abs(prominenceFlow(.35,2.,.7)-prominenceFlow(.35,2.001,.7))<.01,"continuous plasma flow");
 bool flowChanged=false;for(int j=0;j<20;++j)flowChanged|=std::abs(prominenceFlow(j/20.,0.,.7)-prominenceFlow(j/20.,.4,.7))>.1;
 check(flowChanged,"moving plasma packets");
 std::size_t visibleArcs=0;
 for(int k=0;k<8;++k){
  auto loop=stellarProminence(seed,k,0.),again=stellarProminence(seed,k,0.),later=stellarProminence(seed,k,4.);
  auto a=prominencePoint(loop,0.),b=prominencePoint(loop,1.),top=prominencePoint(loop,.5);
  check(std::abs(a.length()-1.)<1e-12&&std::abs(b.length()-1.)<1e-12,"magnetic footpoints");
  for(double strand:{-1.,0.,1.}){
   check((a-prominencePoint(loop,0.,strand)).length()<1e-12&&(b-prominencePoint(loop,1.,strand)).length()<1e-12,"braided strands anchored");
   for(int j=0;j<=32;++j)check(prominencePoint(loop,j/32.,strand).length()>=1.-1e-12,"braid remains outside surface");
  }
  check((prominencePoint(loop,.5,-1.)-prominencePoint(loop,.5,1.)).length()>.00001,"distinct strand centers");
  check(top.length()>1.05&&top.length()<1.25,"bounded prominence height");
  check((top-prominencePoint(again,.5)).length()==0.,"frozen prominence");
  check((top-prominencePoint(later,.5)).length()>.001,"rotating prominence");
  for(int j=0;j<=48;++j){auto p=prominencePoint(loop,double(j)/48.);check(p.length()>=1.-1e-12,"arc above surface");visibleArcs+=prominenceOffLimb({0,0,4},p);}
 }
 check(visibleArcs>0,"visible coronal arcs");
 check(!prominenceOffLimb({0,0,4},{0,0,-1.2}),"far arc occulted");
 check(!prominenceOffLimb({0,0,4},{0,0,1.2}),"no disk overlay");
 check(prominenceOffLimb({0,0,4},{1.2,0,0}),"off limb emission");
 std::cout<<"Stellar photometry tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
