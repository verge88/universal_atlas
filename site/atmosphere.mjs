// Dimensionless planet radii. Coefficients are illustrative, not measured atmosphere fits.
export const ATMOSPHERES={
 ocean:{height:.045,rayleigh:[.13,.30,.68],mie:.055,clouds:true},
 desert:{height:.035,rayleigh:[.38,.22,.11],mie:.18,clouds:true},
 ice:{height:.028,rayleigh:[.10,.23,.47],mie:.035,clouds:true},
 rock:{height:.020,rayleigh:[0,0,0],mie:0,clouds:false}
};
export function raySphere(origin,dir,radius){
 const a=dir.reduce((s,x)=>s+x*x,0),b=origin.reduce((s,x,i)=>s+x*dir[i],0),c=origin.reduce((s,x)=>s+x*x,0)-radius*radius;
 const d=b*b-a*c;if(!(a>0)||d<0)return null;
 const h=Math.sqrt(d);return [(-b-h)/a,(-b+h)/a];
}
export function rayleighPhase(mu){return 3*(1+mu*mu)/(16*Math.PI)}
export function miePhase(mu,g=.76){return (1-g*g)/(4*Math.PI*Math.pow(1+g*g-2*g*mu,1.5))}
export function sunVector(degrees){const a=degrees*Math.PI/180;return [Math.cos(a)*Math.cos(.25),Math.sin(.25),Math.sin(a)*Math.cos(.25)]}
export function opticalDensity(height,scale){return Math.exp(-Math.max(0,height)/scale)}
