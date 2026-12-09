// Schwarzschild units G=c=M=1. Null geodesics in their orbital plane.
export const CRITICAL_B=3*Math.sqrt(3);
export const SOLAR_MASS_RADIUS_KM=1.476625;
export function scales(mass){
 if(!Number.isFinite(mass)||mass<=0)throw new RangeError('Invalid mass');
 const m=SOLAR_MASS_RADIUS_KM*mass;
 return {horizonKm:2*m,photonKm:3*m,iscoKm:6*m,shadowImpactKm:CRITICAL_B*m};
}
export function impactParameter(r,alpha){
 if(!(r>3)||!Number.isFinite(alpha))throw new RangeError('Invalid observer');
 return r*Math.sin(alpha)/Math.sqrt(1-2/r);
}
export function shadowAngle(r){return Math.asin(CRITICAL_B*Math.sqrt(1-2/r)/r)}
export function step(u,v,h){
 const a=x=>3*x*x-x;
 const k1=v,l1=a(u),k2=v+h*l1/2,l2=a(u+h*k1/2),
 k3=v+h*l2/2,l3=a(u+h*k2/2),k4=v+h*l3,l4=a(u+h*k3);
 return [u+h*(k1+2*k2+2*k3+k4)/6,v+h*(l1+2*l2+2*l3+l4)/6];
}
export function trace(r,alpha,h=.01,maxSteps=4000){
 const b=impactParameter(r,alpha);
 if(b<1e-8)return {state:Math.cos(alpha)>0?'captured':'escaped',phi:0};
 let u=1/r,v=Math.cos(alpha)/b;
 for(let i=0;i<maxSteps;i++){
  [u,v]=step(u,v,h);
  if(u>=.5)return {state:'captured',phi:(i+1)*h};
  if(u<=1/r&&v<0)return {state:'escaped',phi:(i+1)*h};
 }
 return {state:'unresolved',phi:maxSteps*h};
}
