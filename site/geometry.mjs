export function cartesian(ra,dec,distance){const a=ra*Math.PI/180,b=dec*Math.PI/180;return [distance*Math.cos(b)*Math.cos(a),distance*Math.sin(b),-distance*Math.cos(b)*Math.sin(a)]}
export function displayPosition(o,mode){const d=o.distance;return cartesian(o.ra,o.dec,mode==='cosmic'?Math.log10(1+d)*20:d)}
export function visible(o,mode,kind){return (kind==='all'||o.kind===kind)&&(mode==='cosmic'||o.distance<=(mode==='local'?30:5000))}
