#include "atlas/body_visual.hpp"
#include "atlas/solar.hpp"
#include "atlas/elevation.hpp"
#include "atlas/scientific_maps.hpp"
#include "atlas/atmosphere_lut.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
int main(){try{
 if(planetDetailWeight(100.,128.)!=0.||planetDetailWeight(320.,128.)!=0.||planetDetailWeight(640.,128.)!=1.||planetDetailWeight(800.,128.)!=1.)throw std::runtime_error("planet detail footprint");
 if(planetAtmosphereSamples(0)!=8||planetAtmosphereSamples(2)!=24||planetCloudSamples(2)!=8)throw std::runtime_error("planet quality budgets");
 if(planetUltraMap(200.,1)||planetUltraMap(359.,1)||!planetUltraMap(360.,1)||planetUltraMap(10000.,0)||planetUltraMap(179.,2)||!planetUltraMap(180.,2))throw std::runtime_error("planet texture LOD");
 auto relief=planetReliefInterval(3.,0.,-.003,.007);
 if(!relief||std::abs(relief->begin-1.993)>1e-12||std::abs(relief->end-2.003)>1e-12)throw std::runtime_error("DEM intersection bracket");
 auto grazing=planetReliefInterval(3.,1.005,-.003,.007);
 if(!grazing||grazing->end<=3.||planetReliefInterval(3.,1.1,-.003,.007))throw std::runtime_error("DEM silhouette bracket");
 ElevationGrid dem(4,2,{100,200,-300,400,100,200,-300,400},.5);
 if(dem.width()!=4||dem.height()!=2||dem.metres(2,1)!=-150.)throw std::runtime_error("DEM upload scale");
 if(planetReliefRoughness(4)<=0.||planetReliefRoughness(9)>=1.)throw std::runtime_error("rock roughness range");
 auto zenith=atmosphereColumns(0.,1.,.00319,.020),horizon=atmosphereColumns(0.,0.,.00319,.020);
 if(std::abs(zenith.molecular-(1.-std::exp(-.020/.00319)))>.001||horizon.molecular<zenith.molecular*10.)throw std::runtime_error("spherical optical columns");
 auto high=atmosphereColumns(.010,1.,.00319,.020);
 if(high.molecular>=zenith.molecular*.06||atmosphereColumns(.020,1.,.00319,.020).molecular>1e-9)throw std::runtime_error("altitude optical columns");
 auto lut=makeAtmosphereLut(.00319,.020,.42);
 if(lut.size()!=std::size_t(atmosphereLutWidth)*atmosphereLutHeight*4)throw std::runtime_error("atmosphere table dimensions");
 for(std::size_t i=0;i<lut.size();i+=4)if(!std::isfinite(lut[i])||!std::isfinite(lut[i+1])||lut[i]<0.f||lut[i+1]<0.f||lut[i+2]<0.f||lut[i+2]>1.f)throw std::runtime_error("atmosphere LUT finite bounds");
 auto science=std::filesystem::temp_directory_path()/"ua-science-ready-test";
 std::filesystem::remove_all(science);
 auto pack=science/"scientific"/"mars-32768";
 std::filesystem::create_directories(pack/"data"/"surface-pages"/"mars");
 std::filesystem::create_directories(pack/"data"/"textures"/"ultra");
 std::ofstream(pack/"data"/"surface-pages"/"mars"/"index.txt")<<"UA-COLOR-1 6 32768 16384";
 std::ofstream(pack/"data"/"textures"/"ultra"/"mars.jpg")<<"test";
 if(scienceData(science,"mars")!=science)throw std::runtime_error("unpublished scientific pack ignored");
 std::ofstream(pack/"ready.txt")<<"ready";
 if(scienceData(science,"mars")!=pack/"data"||scienceData(science,"earth_daymap")!=science)throw std::runtime_error("published scientific pack selection");
 auto paths=planetMapCandidates(science,"mars",true);
 if(paths.size()!=3||paths[0]!=pack/"data"/"textures"/"ultra"/"mars.jpg"||paths[1]!=science/"textures"/"ultra"/"mars.jpg"||paths[2]!=science/"textures"/"mars.jpg")throw std::runtime_error("Detailed map fallback order");
 auto basePaths=planetMapCandidates(science,"mars",false);
 if(basePaths.size()!=3||basePaths.front()!=science/"textures"/"mars.jpg")throw std::runtime_error("Base map fallback order");
 std::filesystem::remove_all(science);
 if(solarTerrainVisible(128.,1.)||solarTerrainVisible(2.,1.)||!solarTerrainVisible(1.7,1.)||!solarTerrainVisible(1.001,1.))throw std::runtime_error("Solar hand-off keeps orbital photographs until close");
 if((guardOpaqueApproach({-4,0,0},{4,0,0},1.001)-Vec{-1.001,0,0}).length()>1e-9)throw std::runtime_error("Fast approach tunnels through opaque model");
 if(guardOpaqueApproach({.1,0,0},{0,0,0},1.001).length()<1.001-1e-10)throw std::runtime_error("Restored camera inside model");
 if((guardOpaqueApproach({1.001,0,0},{3,0,0},1.001)-Vec{3,0,0}).length()>1e-9)throw std::runtime_error("Outbound camera blocked");
 if((guardOpaqueApproach({-4,2,0},{4,2,0},1.001)-Vec{4,2,0}).length()>1e-9)throw std::runtime_error("Flyby outside silhouette blocked");
 if(planetNightMask(0.)!=0.||planetCityRadiance(1.,-.035)!=0.||planetCityRadiance(1.,-.18)<.119)throw std::runtime_error("night and twilight separation");
 if(std::abs(planetSolarIncidence(0.,.00465)-2.*.00465/(3.*pi))>1e-12)throw std::runtime_error("uniform solar disk mean incidence");
 if(planetInspectionLevel(3)<=planetInspectionLevel(9)||planetInspectionLevel(0)!=0.)throw std::runtime_error("night inspection profile");
 if(planetNightMask(-1.)!=1.||planetNightMask(.2)!=0.||planetCityRadiance(1.,.1)!=0.||planetCityRadiance(.01,-1.)!=0.||planetCityRadiance(1.,-1.)<.119)throw std::runtime_error("night emission mask");
 if(planetTwilightSky(-.1,0.,0.)!=0.||planetTwilightSky(-.3,.00133,.016)!=0.||planetTwilightSky(-.01,.00133,.016)>=planetTwilightSky(0.,.00133,.016)||planetTwilightSky(.5,.00133,.016)!=1.)throw std::runtime_error("bounded twilight");
 double twilightPrev=0.;for(int i=0;i<=300;++i){
  double mu=-.3+i*.001,q=planetTwilightSky(mu,.00133,.016);
  if(!std::isfinite(q)||q<twilightPrev-1e-12||q>1.)throw std::runtime_error("twilight monotonicity");
  twilightPrev=q;
 }
 auto black=planetTone({0,0,0}),dim=planetTone({.001,.004,.002}),bright=planetTone({4,16,8});
 if(black.length()!=0.||std::abs(dim.y/dim.x-4.)>1e-12||std::abs(dim.z/dim.x-2.)>1e-12||bright.y>1.||bright.x<0.||bright.z<0.||bright.y<bright.z||bright.z<bright.x)throw std::runtime_error("planet luminance tone mapping");
 if(planetEmissionTop(3,true,0.)!=.060||planetEmissionTop(3,false,1.)!=0.||planetEmissionTop(9,true,0.)!=0.||planetEmissionTop(5,true,1.)!=.025)throw std::runtime_error("upper atmospheric emission shell");
 if(planetEmissionBand(.015,.015,.003)!=1.||planetEmissionBand(.038,.015,.003)>1e-10||planetEmissionBand(.038,.038,.010)!=1.)throw std::runtime_error("separate upper emission bands");
 auto glowLimb=planetRayInterval(3.,1.02*1.02,1.06,1e30);
 if(!glowLimb||planetRayInterval(3.,1.02*1.02,1.016,1e30))throw std::runtime_error("upper glow above scattering atmosphere");
 constexpr double solarRadius=.003;
 if(planetSolarIncidence(-.1,solarRadius)!=0.||planetSolarIncidence(.5,solarRadius)!=.5||planetSolarIncidence(0.,solarRadius)<=0.)throw std::runtime_error("finite solar disk horizon");
 double prev=0.;for(int i=0;i<=200;++i){
  double mu=-.01+i*.0001,incidence=planetSolarIncidence(mu,solarRadius);
  if(!std::isfinite(incidence)||incidence<prev-1e-12)throw std::runtime_error("monotone terminator");
  prev=incidence;
 }
 if(planetLunarLambert(0.,.5,.58)!=0.||std::abs(planetLunarLambert(1.,1.,.58)-1.)>1e-12||planetLunarLambert(.3,.5,.58)<=.3)throw std::runtime_error("regolith photometry");
 if(!std::isfinite(planetAirMass(0.,.00319))||planetAirMass(0.,.00319)<=planetAirMass(.6,.00319)||planetAirMass(.6,.00319)<=planetAirMass(1.,.00319))throw std::runtime_error("finite atmospheric horizon");
 auto nearShell=planetRayInterval(2.,0.,1.016,1.);
 if(!nearShell||std::abs(nearShell->begin-.984)>1e-12||nearShell->end!=1.)throw std::runtime_error("weather shell clipped at surface");
 auto outward=planetRayInterval(-1.005,0.,1.016,100.);
 if(!outward||outward->begin!=0.||std::abs(outward->end-.011)>1e-12)throw std::runtime_error("inside atmosphere outward ray");
 if(planetRayInterval(-2.,0.,1.016,100.)||planetRayInterval(2.,2.,1.016,100.))throw std::runtime_error("weather ray misses");
 if(earthCloudVertical(earthCloudBase)!=0.||earthCloudVertical(earthCloudTop)!=0.||earthCloudVertical(.0012)<.99)throw std::runtime_error("cloud density altitude envelope");
 auto b=bodyBounds({0,0,4},1,800,600);
 if(!b||b->x0>=400||b->x1<=400)throw std::runtime_error("centered globe");
 if(bodyBounds({0,0,-4},1,800,600))throw std::runtime_error("behind camera");
 if(!bodyBounds({3,0,4},1,800,600))throw std::runtime_error("limb intersects viewport");
 if(!bodyBounds({0,0,.5},1,800,600))throw std::runtime_error("near plane");
 if(std::abs(bodyFocusDistance(6371)*auKm*pcAu/6371-4)>1e-12)throw std::runtime_error("radius based focus");
 Vec v{.00001,-.00002,.00003};
 for(int id=0;id<=lastSolarBody;++id){
  constexpr double epoch=2460000.;
  if((bodyToWorld(worldToBody(v,id,epoch),id,epoch)-v).length()>1e-15)throw std::runtime_error("body frame roundtrip");
  // A reciprocal scale error can pass the roundtrip while placing the
  // resolved terrain camera billions of planetary radii from its surface.
  if(std::abs(worldToBody(v,id,epoch).length()/v.length()-1.)>1e-12||
     std::abs(bodyToWorld(v,id,epoch).length()/v.length()-1.)>1e-12)throw std::runtime_error("body frame preserves units");
  double radiusM=solarBodyRadius(id)*1000.;
  for(double ratio:{128.,4.,1.001}){
   Vec relativePc=Vec{.7,.4,.6}.unit()*(ratio*radiusM/metresPerPc);
   Vec localMetres=worldToBody(relativePc,id,epoch)*metresPerPc;
   if(std::abs(localMetres.length()/radiusM-ratio)>1e-10)throw std::runtime_error("resolved planet camera radius");
  }
 }
 auto t=approachFraction({0,0,5},{0,0,-5},1);
 if(!t||std::abs(*t-.4)>1e-12||approachFraction({2,0,5},{2,0,-5},1)||approachFraction({0,0,5},{0,0,6},1))throw std::runtime_error("swept entry");
 for(double jd:{2451545.,2460000.,2460100.}){
 Vec earth=solarBodyPosition(3,jd),moon=solarBodyPosition(moonId,jd),bary=planetPosition(planets[2],jd);
 double km=(moon-earth).length()*auKm;
 if(km<360000||km>406000)throw std::runtime_error("Lunar distance");
 if((earth+(moon-earth)/82.30056-bary).length()>1e-12)throw std::runtime_error("Earth-Moon barycentre");
 Vec face=spinVector((earth-moon).unit(),bodySpin(moonId,jd));if(face.x<.99)throw std::runtime_error("Approximate tidal locking");
 }
 const double a[]={421800,671100,1070400,1882700,238400};
 for(int id=firstOuterMoon;id<=lastSolarBody;++id){
 Vec rel=satelliteRelative(id,2460000.),p=solarBodyPosition(id,2460000.)-solarBodyPosition(satelliteParent(id),2460000.);
 if((p-rel).length()>1e-12||std::abs(rel.length()*auKm-a[id-firstOuterMoon])>a[id-firstOuterMoon]*.02)throw std::runtime_error("Satellite parent-relative orbit");
 if(!isLandable(id)||solarBodyRadius(id)<=0)throw std::runtime_error("Satellite metadata");
 }
 std::cout<<"Body visual tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
