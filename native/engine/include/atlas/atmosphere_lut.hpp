#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace ua {
inline constexpr int atmosphereLutWidth=128,atmosphereLutHeight=64;
struct AtmosphereColumns {double molecular{},aerosol{};};
inline double atmosphereHorizon(double altitude){
 double r=1.+std::max(0.,altitude);
 return -std::sqrt(std::max(0.,1.-1./(r*r)));
}
// Dimensionless density columns normalized to the corresponding scale
// height. Only unobstructed rays are integrated; disk visibility is separate.
inline AtmosphereColumns atmosphereColumns(double altitude,double mu,double H,double thickness){
 if(!(H>0.&&thickness>0.))return {};
 altitude=std::clamp(altitude,0.,thickness);
 mu=std::clamp(mu,atmosphereHorizon(altitude),1.);
 double r=1.+altitude,R=1.+thickness,b=r*mu;
 double distance=std::max(0.,-b+std::sqrt(std::max(0.,b*b+R*R-r*r)));
 constexpr int samples=128;
 double ds=distance/samples;
 AtmosphereColumns result;
 for(int k=0;k<samples;++k){
  double t=(k+.5)*ds;
  double alt=std::max(0.,std::sqrt(std::max(0.,r*r+2.*b*t+t*t))-1.);
  result.molecular+=std::exp(-alt/H)*ds/H;
  result.aerosol+=std::exp(-alt/(.45*H))*ds/(.45*H);
 }
 return result;
}
inline std::vector<float> makeAtmosphereLut(double H,double thickness,double density){
 std::vector<float> result(std::size_t(atmosphereLutWidth)*atmosphereLutHeight*4,0.f);
 if(!(H>0.&&thickness>0.&&density>0.))return result;
 double tau=density*std::sqrt(H);
 for(int y=0;y<atmosphereLutHeight;++y){
  double altitude=thickness*y/(atmosphereLutHeight-1.);
  double horizon=atmosphereHorizon(altitude),sky=0.;
  // Isotropic sky retention proxy: integrate the probability of a further
  // extinction event over the unobstructed solid angle. Not an exact
  // second-order radiance solution; no constant emission in darkness.
  for(int j=0;j<16;++j){
   double mu=horizon+(1.-horizon)*(j+.5)/16.;
   auto col=atmosphereColumns(altitude,mu,H,thickness);
   sky+=1.-std::exp(-tau*(.85*col.molecular+.15*col.aerosol));
  }
  sky*= (1.-horizon)/32.;
  for(int x=0;x<atmosphereLutWidth;++x){
   double u=double(x)/(atmosphereLutWidth-1.);
   auto col=atmosphereColumns(altitude,horizon+(1.-horizon)*u*u,H,thickness);
   auto i=(std::size_t(y)*atmosphereLutWidth+x)*4;
   result[i]=float(col.molecular);result[i+1]=float(col.aerosol);result[i+2]=float(sky);result[i+3]=1.f;
  }
 }
 return result;
}
}
