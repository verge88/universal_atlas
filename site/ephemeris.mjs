// JPL SSD, Approximate Positions of the Planets, Table 1 (1800–2050).
// https://ssd.jpl.nasa.gov/planets/approx_pos.html
// a (AU), e, I, L, longitude of perihelion, longitude of node (degrees).
// Rates per Julian century. Time input approximates TDB with UTC.
const entries=[
['Mercury','Меркурий',2439.7,0xb6aaa0,[.38709927,.20563593,7.00497902,252.25032350,77.45779628,48.33076593],[.00000037,.00001906,-.00594749,149472.67411175,.16047689,-.12534081]],
['Venus','Венера',6051.8,0xe7bd7e,[.72333566,.00677672,3.39467605,181.97909950,131.60246718,76.67984255],[.00000390,-.00004107,-.00078890,58517.81538729,.00268329,-.27769418]],
['Earth','Земля (барицентр Земля–Луна)',6371,0x538ed4,[1.00000261,.01671123,-.00001531,100.46457166,102.93768193,0],[.00000562,-.00004392,-.01294668,35999.37244981,.32327364,0]],
['Mars','Марс',3389.5,0xd66f48,[1.52371034,.09339410,1.84969142,-4.55343205,-23.94362959,49.55953891],[.00001847,.00007882,-.00813131,19140.30268499,.44441088,-.29257343]],
['Jupiter','Юпитер',69911,0xcfa88a,[5.20288700,.04838624,1.30439695,34.39644051,14.72847983,100.47390909],[-.00011607,-.00013253,-.00183714,3034.74612775,.21252668,.20469106]],
['Saturn','Сатурн',58232,0xe2cc9c,[9.53667594,.05386179,2.48599187,49.95424423,92.59887831,113.66242448],[-.00125060,-.00050991,.00193609,1222.49362201,-.41897216,-.28867794]],
['Uranus','Уран',25362,0x8dd6df,[19.18916464,.04725744,.77263783,313.23810451,170.95427630,74.01692503],[-.00196176,-.00004397,-.00242939,428.48202785,.40805281,.04240589]],
['Neptune','Нептун',24622,0x5577db,[30.06992276,.00859048,1.77004347,-55.12002969,44.96476227,131.78422574],[.00026291,.00005105,.00035372,218.45945325,-.32241464,-.00508664]]
];
export const PLANETS=entries.map(([id,name,radiusKm,color,base,rate])=>({id,name,radiusKm,color,base,rate}));
export const AU_KM=149597870.7, DAY_MS=86400000;
export const MIN_TIME=Date.UTC(1800,0,1), MAX_TIME=Date.UTC(2051,0,1)-1;
const rad=Math.PI/180;
export function julianDate(ms){if(!Number.isFinite(ms))throw new RangeError('Invalid time');return ms/DAY_MS+2440587.5}
export function elements(planet,ms){
 if(ms<MIN_TIME||ms>MAX_TIME)throw new RangeError('Date outside JPL model range');
 const t=(julianDate(ms)-2451545)/36525;
 const [a,e,i,l,p,n]=planet.base.map((v,k)=>v+planet.rate[k]*t);
 return {a,e,i:i*rad,m:(((l-p)%360+540)%360-180)*rad,w:(p-n)*rad,n:n*rad};
}
export function solveKepler(m,e){
 if(!Number.isFinite(m)||!(e>=0&&e<1))throw new RangeError('Invalid elliptical orbit');
 let E=m;
 for(let i=0;i<50;i++){const d=(E-e*Math.sin(E)-m)/(1-e*Math.cos(E));E-=d;if(Math.abs(d)<1e-13)return E}
 throw new Error('Kepler solver did not converge');
}
export function pointOnOrbit(o,E){
 const x=o.a*(Math.cos(E)-o.e),y=o.a*Math.sqrt(1-o.e*o.e)*Math.sin(E);
 const u=x*Math.cos(o.w)-y*Math.sin(o.w),v=x*Math.sin(o.w)+y*Math.cos(o.w);
 return [u*Math.cos(o.n)-v*Math.cos(o.i)*Math.sin(o.n),u*Math.sin(o.n)+v*Math.cos(o.i)*Math.cos(o.n),v*Math.sin(o.i)];
}
export function position(planet,ms){const o=elements(planet,ms);return pointOnOrbit(o,solveKepler(o.m,o.e))}
export function orbit(planet,ms,segments=180){const o=elements(planet,ms);return Array.from({length:segments+1},(_,i)=>pointOnOrbit(o,i/segments*Math.PI*2))}
export function advanceTime(ms,seconds,daysPerSecond){return Math.max(MIN_TIME,Math.min(MAX_TIME,ms+seconds*daysPerSecond*DAY_MS))}
