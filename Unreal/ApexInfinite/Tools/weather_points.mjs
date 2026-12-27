// Bake the topmost exposed surface, including glass as an occluder. The game
// only needs the resulting contact points; no CPU mesh reads or ray casts.
export function weatherPoints(id, primitives, toUeCm) {
  const pitch = 221;
  const heights = new Float64Array(521 * pitch).fill(-Infinity);
  const valid = new Uint8Array(heights.length);
  const offset = (x,y) => (x + 260) * pitch + y + 110;
  const finish = /^(BodyPaint|CarbonWeave(_Exterior)?|CarbonFiber|EXT_Carbon|EXT_Wing_Metal|roof|wing_black|body_black|CSR2_Carbon1M?|PianoBlack|BlackTrim|RoofTrim)$/i;
  for (const p of primitives) {
    const xyz = p.positions.map(toUeCm);
    const ok = finish.test(p.materialName);
    for (let t = 0; t < p.indices.length; t += 3) {
      const [ax,ay,az] = xyz[p.indices[t]], [bx,by,bz] = xyz[p.indices[t+1]], [cx,cy,cz] = xyz[p.indices[t+2]];
      if (Math.max(az,bz,cz) < 52) continue;
      const det = (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
      if (Math.abs(det) < 1e-8) continue;
      const xmax = Math.min(257,Math.max(ax,bx,cx)), ymax = Math.min(107,Math.max(ay,by,cy));
      for (let x = Math.max(-257,Math.ceil(Math.min(ax,bx,cx))); x<=xmax; ++x)
      for (let y = Math.max(-107,Math.ceil(Math.min(ay,by,cy))); y<=ymax; ++y) {
        const u = ((x-ax)*(cy-ay)-(y-ay)*(cx-ax))/det;
        const v = ((y-ay)*(bx-ax)-(x-ax)*(by-ay))/det;
        if (u < -1e-6 || v < -1e-6 || u+v>1.000001) continue;
        const i = offset(x,y), z = az + u*(bz-az) + v*(cz-az);
        if (z > heights[i]) { heights[i] = z; valid[i] = ok; }
      }
    }
  }
  // Confirm each 5 cm neighbourhood is smooth and entirely on a solid panel.
  const groups = [[],[],[]];
  for (let x=-237;x<=237;x+=2) for (let y=-88;y<=88;y+=2) {
    const i=offset(x,y), z=heights[i];
    if (!valid[i] || z<55 || (Math.abs(x)<70 && z<76)) continue;
    const dx=(heights[i+pitch]-heights[i-pitch])/2, dy=(heights[i+1]-heights[i-1])/2;
    const l=Math.hypot(dx,dy,1);
    if (!(l < 1.13)) continue;
    let clear=true;
    for (let a=-2;a<=2;a++) for (let b=-2;b<=2;b++) {
      const j=offset(x+a,y+b);
      if (!valid[j] || Math.abs(heights[j]-z-dx*a-dy*b)>.12) clear=false;
    }
    if (clear) groups[x>78?0:x< -77?2:1].push([x,y,z,-dx/l,-dy/l,1/l]);
  }
  // Prefer spatially separated contacts. Open-top models get shoulder panels
  // in the centre band when there is no roof.
  const points=[];
  for(let round=0;round<8;round++) for(const group of groups) {
    let best, max=-Infinity;
    for(const q of group) {
      let d=8100;
      for(const p of points) d=Math.min(d,(q[0]-p[0])**2+(q[1]-p[1])**2);
      const score=d + 5*q[2] + 150*q[5];
      if(d>=12**2 && score>max) {best=q;max=score;}
    }
    if (!best) throw Error(id+' has too few contacts at round '+round+' in band '+groups.indexOf(group));
    points.push(best);
  }
  console.log(id,groups.map(g=>g.length),points.slice(0,3).map(p=>p.slice(0,3).map(Math.round)));
  return '    { // '+id+'  (front, centre, rear)\n'+points.map(p=>'        {'+
    p.map((v,i)=>+v.toFixed(i<3?3:5)).join(', ')+'},').join('\n')+'\n    },';
}
