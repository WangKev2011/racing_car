import * as T from 'three'
import { CAR_BY_ID } from './catalog'
import type { CarId, CarVisual, PaintSet } from './types'

type XYZ = [number, number, number]
type Mat = T.Material
const V = T.Vector3
const { sin, cos, PI, abs, sqrt, max, min } = Math
const mix = T.MathUtils.lerp
const bell = (x:number) => Math.exp(-x*x)
const sstep = (a:number,b:number,x:number)=>{const t=max(0,min(1,(x-a)/(b-a)));return t*t*(3-2*t)}

function makeHoneycombTex():T.DataTexture{
  const S=64,data=new Uint8Array(S*S*4)
  const cols=8,rows=8
  for(let py=0;py<S;py++)for(let px=0;px<S;px++){
    const u=(px+.5)/S*cols,v=(py+.5)/S*rows
    const gx=u,gy=v/0.8660254
    const row=Math.floor(gy)
    const fx=gx-(row&1?0.5:0)-Math.floor(gx-(row&1?0.5:0))-0.5
    const fy=(gy-row-0.5)*0.8660254
    const ax=abs(fx),ay=abs(fy)
    const d=max(ax*0.8660254+ay*0.5,ay)
    const wall=sstep(0.32,0.40,d)
    const hi=sstep(0.41,0.46,d)*(py%8<4?1:.55)
    const r=Math.round(5+36*wall+24*hi)
    const g=Math.round(6+39*wall+26*hi)
    const b=Math.round(8+44*wall+30*hi)
    data.set([r,g,b,255],(py*S+px)*4)
  }
  const t=new T.DataTexture(data,S,S)
  t.wrapS=t.wrapT=T.RepeatWrapping
  t.repeat.set(9,4.5)
  t.generateMipmaps=true
  t.minFilter=T.LinearMipmapLinearFilter
  t.colorSpace=T.SRGBColorSpace
  t.needsUpdate=true
  return t
}

function makeStitchedLeatherTex(stitchRGB:[number,number,number]):T.DataTexture{
  const S=128,data=new Uint8Array(S*S*4)
  for(let py=0;py<S;py++)for(let px=0;px<S;px++){
    // Subtle Alcantara / Nappa micro-grain
    const h=((px*73856093)^(py*19349663))&255
    const grain=(h/255-0.5)*7
    let r=19+grain,g=20+grain,b=23+grain
    // Recessed double seam channel & contrast stitches along top/bottom borders
    const edgeDist=min(py,S-1-py)
    if(edgeDist===8||edgeDist===9){r*=0.55;g*=0.55;b*=0.55}
    if((edgeDist===5||edgeDist===12)&&(px%8)<5){
      r=stitchRGB[0];g=stitchRGB[1];b=stitchRGB[2]
    }
    data.set([max(0,min(255,Math.round(r))),max(0,min(255,Math.round(g))),max(0,min(255,Math.round(b))),255],(py*S+px)*4)
  }
  const t=new T.DataTexture(data,S,S)
  t.wrapS=t.wrapT=T.RepeatWrapping
  t.repeat.set(6,2)
  t.generateMipmaps=true
  t.minFilter=T.LinearMipmapLinearFilter
  t.colorSpace=T.SRGBColorSpace
  t.needsUpdate=true
  return t
}

function makeClusterTex(accentRGB:[number,number,number]):T.DataTexture{
  const W=128,H=64,data=new Uint8Array(W*H*4)
  for(let py=0;py<H;py++)for(let px=0;px<W;px++){
    const u=px/W,v=py/H
    let r=8,g=10,b=14
    // Central digital tachometer arc
    const dx=(u-0.5)*2.0,dy=(v-0.46)*1.05
    const rad=sqrt(dx*dx+dy*dy)
    const ang=Math.atan2(dy,dx)
    if(rad>0.33&&rad<0.44&&ang>-0.65&&ang<3.79){
      const tick=((Math.round((ang+0.65)*14))%2===0)?1:0.45
      if(ang<0.15&&dx>0){r=235;g=32;b=26}
      else {r=Math.round(accentRGB[0]*tick);g=Math.round(accentRGB[1]*tick);b=Math.round(accentRGB[2]*tick)}
    }
    // Inner crisp ring
    if(abs(rad-0.31)<0.016){r=70;g=84;b=102}
    // Side telemetry bars (temp, oil, ALA aero)
    if((u>0.06&&u<0.21)||(u>0.79&&u<0.94)){
      const bar=py%6<3&&v>0.2&&v<0.82
      if(bar){
        const hi=v>0.64
        r=hi?accentRGB[0]:36;g=hi?accentRGB[1]:155;b=hi?accentRGB[2]:210
      }
    }
    // Top shift light strip
    if(v>0.86&&v<0.93&&u>0.26&&u<0.74&&(px%7)<5){
      const red=u>0.58
      r=red?240:u>0.42?245:55;g=red?34:u>0.42?175:220;b=red?26:u>0.42?25:95
    }
    data.set([r,g,b,255],(py*W+px)*4)
  }
  const t=new T.DataTexture(data,W,H)
  t.colorSpace=T.SRGBColorSpace
  t.needsUpdate=true
  return t
}

function makeConsoleTex(accentRGB:[number,number,number]):T.DataTexture{
  const W=128,H=64,data=new Uint8Array(W*H*4)
  for(let py=0;py<H;py++)for(let px=0;px<W;px++){
    const u=px/W,v=py/H
    let r=9,g=11,b=16
    // Subtle top accent header bar
    if(v>0.83&&v<0.91&&u>0.07&&u<0.93){r=accentRGB[0];g=accentRGB[1];b=accentRGB[2]}
    // Crisp dark telemetry cards & horizontal readout lines
    else if(u>0.07&&u<0.46&&v>0.18&&v<0.74){
      r=18;g=23;b=32
      if(py%9===3&&u>0.11&&u<0.40){r=140;g=195;b=235}
    }else if(u>0.54&&u<0.93&&v>0.18&&v<0.74){
      r=18;g=23;b=32
      if(abs(u-0.735)<0.14&&abs(v-0.46)<0.16){
        const d=sqrt((u-0.735)**2+((v-0.46)*0.55)**2)
        if(abs(d-0.095)<0.015){r=accentRGB[0];g=accentRGB[1];b=accentRGB[2]}
      }
    }
    // Thin outer bezel border
    if(u<0.03||u>0.97||v<0.05||v>0.95){r=34;g=38;b=46}
    data.set([r,g,b,255],(py*W+px)*4)
  }
  const t=new T.DataTexture(data,W,H)
  t.colorSpace=T.SRGBColorSpace
  t.needsUpdate=true
  return t
}

function makeInnerWindshieldTex():T.DataTexture{
  const W=128,H=128,data=new Uint8Array(W*H*4)
  for(let py=0;py<H;py++)for(let px=0;px<W;px++){
    const u=px/(W-1),v=py/(H-1)
    // Ultra-clear center sightline (alpha ~0.035) so road stays crystal clear
    let alpha=0.032
    let r=168,g=208,b=236
    // Subtle curved diagonal sky-reflection bands across the glass
    const diag1=bell(((u*0.85+v*0.55)-0.66)/0.14)
    const diag2=bell(((u*0.75-v*0.42)-0.18)/0.11)
    const sheen=(diag1*0.036+diag2*0.022)*(1-sstep(0.84,0.96,v))
    alpha+=sheen
    r=Math.round(mix(r,238,min(1,sheen*12)))
    g=Math.round(mix(g,246,min(1,sheen*12)))
    b=Math.round(mix(b,255,min(1,sheen*12)))
    // Faint dark dash reflection near lower cowl edge
    const lowRef=(1-sstep(0.0,0.16,v))*0.065
    alpha+=lowRef
    r=Math.round(mix(r,26,lowRef*6))
    g=Math.round(mix(g,32,lowRef*6))
    b=Math.round(mix(b,42,lowRef*6))
    // Top tinted acoustic sunshade band
    const sun=sstep(0.80,0.98,v)
    alpha=mix(alpha,0.40,sun)
    r=Math.round(mix(r,10,sun))
    g=Math.round(mix(g,18,sun))
    b=Math.round(mix(b,28,sun))
    // Smooth fine ceramic frit border around A-pillars, top header & bottom cowl
    const sideEdge=max(1-sstep(0.0,0.032,u),sstep(0.968,1.0,u))
    const botEdge=1-sstep(0.0,0.038,v)
    const topEdge=sstep(0.962,1.0,v)
    const frit=max(sideEdge,botEdge,topEdge)
    const edgeMask=min(1,frit*0.72)
    alpha=mix(alpha,0.72,edgeMask)
    r=Math.round(mix(r,8,edgeMask))
    g=Math.round(mix(g,10,edgeMask))
    b=Math.round(mix(b,14,edgeMask))
    data.set([r,g,b,Math.round(max(0,min(1,alpha))*255)],(py*W+px)*4)
  }
  const t=new T.DataTexture(data,W,H)
  t.wrapS=t.wrapT=T.ClampToEdgeWrapping
  t.colorSpace=T.SRGBColorSpace
  t.needsUpdate=true
  return t
}

// Bake rigid parts together per finish. Retain the indices and smooth normals
// of each surface, including intentional hard edges between adjacent panels.
function batch(parent:T.Group) {
  const bins = new Map<Mat,T.BufferGeometry[]>()
  for (const child of [...parent.children]) {
    if (!(child instanceof T.Mesh)) continue
    child.updateMatrix()
    const m = child.material
    if (!bins.has(m)) bins.set(m,[])
    bins.get(m)!.push(child.geometry.applyMatrix4(child.matrix))
    parent.remove(child)
  }
  for (const [m,list] of bins) {
    const p:number[]=[], n:number[]=[], uv:number[]=[], idx:number[]=[]
    for (const g of list) {
      const start = p.length/3
      for (let i=0;i<(g.index?.count ?? g.attributes.position.count);i++)
        idx.push(start+(g.index ? g.index.getX(i) : i))
      for (const value of g.attributes.position.array) p.push(value)
      for (const value of g.attributes.normal.array) n.push(value)
      for (const value of g.attributes.uv.array) uv.push(value)
      g.dispose()
    }
    const g = new T.BufferGeometry()
    g.setAttribute('position',new T.Float32BufferAttribute(p,3))
    g.setAttribute('normal',new T.Float32BufferAttribute(n,3))
    g.setAttribute('uv',new T.Float32BufferAttribute(uv,2))
    g.setIndex(idx)
    const mesh = new T.Mesh(g,m)
    mesh.castShadow = ['body','tyre','aero'].includes(m.name)
    mesh.receiveShadow = m.name !== 'innerGlass'
    if (m.name === 'innerGlass') mesh.renderOrder = 2
    parent.add(mesh)
  }
}

export function createCarVisual(id:CarId, paint?:PaintSet):CarVisual {
  const spec=CAR_BY_ID[id], A=id==='aventador', H=id==='huayra', B=id==='veyron'
  const L=spec.lengthM/2, W=spec.widthM/2, R=spec.wheelRadius, axle=spec.wheelbaseM/2, roof=spec.heightM
  const group=new T.Group()
  group.name=spec.model
  function sub(parent=group,x=0,y=0,z=0){
    const obj=new T.Group()
    parent.add(obj)
    obj.position.set(x,y,z)
    return obj
  }
  const finish=(color:number,metalness=.25,roughness=.38,name='')=>{
    const m=new T.MeshStandardMaterial({color,metalness,roughness,side:T.DoubleSide})
    m.name=name
    return m
  }
  const body=new T.MeshPhysicalMaterial({name:'body',metalness:A?.42:.32,roughness:.215,clearcoat:1,clearcoatRoughness:.065,side:T.DoubleSide})
  const second=body.clone(), trim=finish(0xeeba45,.47,.29)
  const black=finish(0x07090d,.15,.5), leather=finish(0x1b1d23,.04,.82)
  const alcantara=finish(0x121419,.03,.9)
  const satinDark=finish(0x262a33,.66,.3)
  const alloy=finish(0xbcc5cc,.77,.23), rim=finish(B?0x596473:H?0x896c48:0x4b4946,A?.84:.72,A?.23:.27)
  const svjLip=finish(0xd0cabd,.9,.16)
  const goldCrest=finish(0xdcb349,.84,.22)
  const caliperMat=new T.MeshPhysicalMaterial({color:0xdc1616,metalness:.26,roughness:.18,clearcoat:1,clearcoatRoughness:.06,side:T.DoubleSide})
  const tyre=finish(0x111316,.06,.65,'tyre'), disc=finish(0x36383e,.62,.47)
  const weave=new Uint8Array(16*16*4)
  for(let i=0;i<256;i++){
    const x=i%16,y=i>>4
    const k=((x>>2)+(y>>2))%4<2 ? 22+4*(x%4):36+5*(y%4)
    weave.set([k,k+2,k+6,255],i*4)
  }
  const tex=new T.DataTexture(weave,16,16)
  tex.wrapS=tex.wrapT=T.RepeatWrapping
  tex.repeat.set(32,16)
  tex.generateMipmaps=true
  tex.minFilter=T.LinearMipmapLinearFilter
  tex.colorSpace=T.SRGBColorSpace
  tex.needsUpdate=true
  const carbon=finish(0xffffff,.38,.31,'aero')
  carbon.map=tex
  const ductLining=finish(0x12151a,.12,.75)
  ductLining.envMapIntensity=.26
  const frontCarbon=carbon.clone()
  frontCarbon.envMapIntensity=.30
  frontCarbon.roughness=.47
  const lampCover=new T.MeshPhysicalMaterial({color:0x53677b,roughness:.11,metalness:.12,
    clearcoat:1,transparent:true,opacity:.19,depthWrite:false,side:T.DoubleSide})
  const honeyTex=makeHoneycombTex()
  const honey=finish(0xffffff,.4,.44)
  honey.map=honeyTex
  const radiator=honey.clone()
  radiator.color.setHex(0xb3b8c1)
  radiator.metalness=.20
  radiator.roughness=.69
  radiator.envMapIntensity=.22
  const stitchRGB:[number,number,number]=A?[232,52,24]:H?[198,162,110]:[86,160,235]
  const stitchTex=makeStitchedLeatherTex(stitchRGB)
  const dashMat=finish(0xffffff,.04,.84)
  dashMat.map=stitchTex
  const clusterTex=makeClusterTex(A?[255,152,28]:H?[110,215,255]:[118,195,255])
  const clusterMat=new T.MeshStandardMaterial({color:0x111419,map:clusterTex,emissive:0xffffff,emissiveMap:clusterTex,emissiveIntensity:1.15,roughness:.18,metalness:.1,side:T.DoubleSide})
  const consoleTex=makeConsoleTex(A?[255,112,26]:H?[92,208,255]:[92,168,255])
  const consoleMat=new T.MeshStandardMaterial({color:0x101318,map:consoleTex,emissive:0xffffff,emissiveMap:consoleTex,emissiveIntensity:.9,roughness:.16,metalness:.12,side:T.DoubleSide})
  const innerGlassTex=makeInnerWindshieldTex()
  const innerGlass=new T.MeshPhysicalMaterial({name:'innerGlass',color:0xd8ecff,map:innerGlassTex,metalness:.08,roughness:.05,clearcoat:1,clearcoatRoughness:.04,reflectivity:.85,envMapIntensity:.72,transparent:true,opacity:1,depthWrite:false,side:T.FrontSide})
  const sideInnerGlass=new T.MeshPhysicalMaterial({name:'innerGlass',color:0xc8e4ff,metalness:.06,roughness:.05,clearcoat:1,clearcoatRoughness:.04,envMapIntensity:.65,transparent:true,opacity:.065,depthWrite:false,side:T.FrontSide})
  const mirrorGlass=new T.MeshPhysicalMaterial({color:0x404e60,metalness:.92,roughness:.06,clearcoat:1,side:T.DoubleSide})
  const glass=new T.MeshPhysicalMaterial({color:A?0x525651:0x07121e,metalness:A?.70:.52,roughness:A?.046:.09,clearcoat:1,clearcoatRoughness:.06,transparent:true,opacity:.87,side:T.FrontSide})
  const lamp=(color:number,intensity=1)=>{const m=finish(color);m.emissive.setHex(color);m.emissiveIntensity=intensity;return m}
  const led=lamp(0xd2f6ff), tail=lamp(0xe40801), stop=lamp(0x9b0401), dial=lamp(0x76cfff,1)
  const btnAmber=lamp(0xffa428,.85), btnWhite=lamp(0xdce8f8,.72)
  tail.name='tailLamp'; stop.name='stopLamp'; second.name='secondaryPaint'
  function setPaint(p:PaintSet){
    const c=typeof p==='string'?{primary:p}:p
    body.color.set(c.primary)
    second.color.set(c.secondary ?? (B?(c.primary.toLowerCase()==='#152a4a'?'#1b4a86':'#171b25'):'#191d25'))
    trim.color.set(c.accent ?? (A?'#f23a17':B?'#007ceb':'#ae9373'))
    body.roughness=c.primary==='#171a20'?.44:.21
    body.clearcoatRoughness=c.primary==='#171a20'?.32:.064
  }
  setPaint(paint??spec.paints[0].hex)
  let lights=false
  function setHeadlights(on:boolean){
    lights=on
    led.emissiveIntensity=on?1.3:.42
    tail.emissiveIntensity=on?1:.45
  }
  setHeadlights(true)
  let target=group
  function part(g:T.BufferGeometry,m:Mat,x=0,y=0,z=0){
    const obj=new T.Mesh(g,m)
    obj.position.set(x,y,z)
    target.add(obj)
    return obj
  }
  function box(m:Mat,x:number,y:number,z:number,w:number,h:number,d:number){
    return part(new T.BoxGeometry(w,h,d),m,x,y,z)
  }
  function oval(m:Mat,x:number,y:number,z:number,w:number,h:number,d:number){
    const o=part(new T.SphereGeometry(1,40,20),m,x,y,z)
    o.scale.set(w,h,d)
    return o
  }
  function ring(m:Mat,x:number,y:number,z:number,r:number,t:number){
    return part(new T.TorusGeometry(r,t,8,72),m,x,y,z)
  }
  function pipe(m:Mat,r:number,pts:XYZ[],smooth=false){
    const points=pts.map(p=>new V(...p))
    if(smooth) return part(new T.TubeGeometry(new T.CatmullRomCurve3(points),points.length*3,r,6),m)
    for(let i=1;i<points.length;i++){
      const a=points[i-1],b=points[i],mid=a.clone().lerp(b,.5)
      part(new T.CylinderGeometry(r,r,a.distanceTo(b)+r*.42,8),m,mid.x,mid.y,mid.z)
        .quaternion.setFromUnitVectors(new V(0,1,0),b.clone().sub(a).normalize())
    }
  }
  function sheet(m:Mat,u:number,v:number,fn:(a:number,b:number)=>XYZ,flip=false,uvRect=[0,0,1,1]){
    const g=new T.BufferGeometry(),p:number[]=[],uv:number[]=[],ix:number[]=[]
    for(let j=0;j<=v;j++)for(let i=0;i<=u;i++){
      p.push(...fn(i/u,j/v));uv.push(mix(uvRect[0],uvRect[2],i/u),mix(uvRect[1],uvRect[3],j/v))
      const k=j*(u+1)+i
      if(i<u&&j<v)ix.push(k,k+1,k+u+1,k+1,k+u+2,k+u+1)
    }
    if(flip)ix.reverse()
    g.setIndex(ix)
    g.setAttribute('position',new T.Float32BufferAttribute(p,3))
    g.setAttribute('uv',new T.Float32BufferAttribute(uv,2))
    g.computeVertexNormals()
    part(g,m)
  }
  const sides=[-1,1]
  const nose=A?-1.22:H?-1.08:-1.01, back=H?1.47:1.2
  // Longitudinal stations. The bumper wraps around the corners, while
  // wheel arch samples stay in true axle coordinates.
  // Loft the SVJ on transverse sections. Linear faces meet at a narrow bevel,
  // so a moving highlight follows a stamped fold instead of a rounded bulge.
  function section(x:number, stations:readonly number[], values:readonly number[]):number {
    let i=1
    while(i<stations.length-1 && x>stations[i]) i++
    return mix(values[i-1],values[i],T.MathUtils.clamp((x-stations[i-1])/(stations[i]-stations[i-1]),0,1))
  }
  const width=(z:number)=>W*(1-(H?.105:B?.055:.077)*bell(z/.85)-(A?.139:.18)*(abs(z)/L)**9)
  const endZ=(z:number,x:number)=>{
    if (A && z < 0) {
      const edge = -axle-R+.04
      const t = T.MathUtils.clamp((edge-z)/(edge+L),0,1)
      // Monotone through the front corner so the skin cannot fold back over the lights.
      return z+section(abs(x),[0,.37,.70,.91,1],[0,.010,.105,.242,.322])*t*t*(2-t)
    }
    return z-Math.sign(z)*(A?.19:.28)*abs(x)**(A?1.8:2.6)*(abs(z)/L)**8
  }
  const spine=(z:number)=> A ? section(z,[-L,-2.14,-1.74,-1.18,-.5,.32,1.16,L],[.409,.521,.615,.702,.708,.727,.791,.695]) : .717+(B?.06:0)+.075*z/L-(A?.212:H?.18:.13)*max(0,-z/L)**3-.075*max(0,z/L)**5
  const arch=(z:number)=>R+sqrt(max(0,(R+.027)**2-(abs(z)-axle)**2))
  function deck(x:number,z:number,lift=0):XYZ{
    const f=abs(x)
    let y:number
    if(A){
      const front=sstep(.05,-.75,z)
      const crown=max(arch(z)+.036, section(z,[-L,-2.10,-1.80,-axle,-1,-.55,.26,axle,L],[.47,.599,.741,.786,.765,.742,.749,.826,.740]))
      const chine=.53+.08*sstep(-L,-1.2,z)
      const center=spine(z)
      const height=section(f,[0,chine-.024,chine,chine+.028,.83,.90,.963,1],
        [center,center+.010,center+.012,center+.018,
         max(center+.034,crown-.013),crown,crown-.012,crown-.048])
      // The inboard edge of the tyre also needs clearance under the fender.
      const tyreCap=R+sqrt(max(0,(R+.010)**2-(abs(z)-axle)**2))+.012
      const archEnvelope=mix(height,max(height,tyreCap),sstep(.58,.66,f))
      const [lead,trail]=lampBounds(f)
      const dz=z+L
      const lampRebate=.069*sstep(.42,.54,f)*sstep(.959,.868,f)*
        (1-sstep(lead,trail+.038,dz))*sstep(-.16,lead,dz)
      y=archEnvelope+.007*(1-f)*front-lampRebate+lift
    }else{
      const hump=bell((abs(z)-axle)/.63)
      const peak=max(spine(z)+.024+(H?.146:.099)*hump,arch(z)+.121)
      const t=bell((f-.8)/(B?.48:.275))
      y=mix(spine(z),peak,t)-.071*(max(0,f-.82)/.18)**2+.012*bell((f-.53)/.13)+lift
    }
    // Depress the exterior deck strictly inside the enclosed cabin footprint so
    // exterior paint never slices through the dashboard, door cards or footwell.
    if(lift===0){
      const cabDip=sstep(.84,.66,f)*sstep(nose+.16,nose+.34,z)*sstep(.44,.28,z)
      if(cabDip>0)y=mix(y,.25,cabDip)
    }
    return [x*width(z),y,endZ(z,x)]
  }
  const skin=(x:number)=>H&&abs(x)<.18?carbon:body
  // The five-sided lamp aperture is cut out of the deck. The liner and
  // optics can now sit below the panel instead of projecting through it.
  const lampWidths=[.465,.535,.675,.881,.895]
  const lampLeading=[.295,.124,.157,.451,.532]
  const lampTrailing=[.299,.497,.568,.648,.538]
  function lampBounds(x:number):[number,number] {
    return [section(x,lampWidths,lampLeading),section(x,lampWidths,lampTrailing)]
  }
  const cuts=A? [0,.23,...lampWidths,.96,1] : [0,.18,.57,.8,1]
  for(const sign of sides)for(let i=1;i<cuts.length;i++){
    const l=cuts[i-1],r=cuts[i], inLamp=A&&l>=lampWidths[0]&&r<=lampWidths[4]
    const deckBand=(u:number,v:number,back:boolean):XYZ=>{
      const x=mix(l,r,u), bounds=lampBounds(x)
      const z=back?mix(-L+bounds[1],L,v):mix(-L,-L+bounds[0],v)
      return deck(sign*x,z)
    }
    if(inLamp){
      sheet(body,9,12,(u,v)=>deckBand(u,v,false),sign>0)
      sheet(body,9,164,(u,v)=>deckBand(u,v,true),sign>0)
    }else{
      sheet(skin((l+r)/2),15,168,(u,v)=>deck(sign*mix(l,r,u),mix(-L,L,v)),sign>0)
    }
  }
  const flank=(z:number,y:number,s:number,out=0):XYZ=>{
    if(A){
      const shoulder=.605+.088*z
      const crease=-.022*bell((y-.32)/.12)*bell(z/.7)+section(y-shoulder,[-.46,-.31,-.08,-.012,.003,.024,.20],
        [-.035,-.060,-.012,.015,.018,.011,-.020])*bell(z/1.7)
      const frontU=sstep(-L+.04,-axle-R-.04,z)
      const cornerTop=.151+.215*frontU
      const frontPocket=.077*frontU*sstep(-axle-R+.012,-axle-R-.10,z)*
        sstep(.13,.18,y)*sstep(cornerTop+.025,cornerTop-.020,y)
      return [s*(width(z)-.060*abs((y-.55)/.45)+crease-frontPocket+out),y,endZ(z,1)]
    }
    const crease=bell((y-.59-.056*z)/.07)*.029
    const scoop=bell((y-.39)/.155)*bell((z-.36)/.51)*.048
    const shape=crease*bell(z/.93)-scoop
    return [s*(width(z)-.086*((y-.55)/.45)**2+shape+out),y,endZ(z,1)]
  }
  for(const s of sides){
    const arc=R+.027
    const stations=[-L]
    for(const a of [-axle,axle]){
      const start=stations.at(-1)!
      for(let i=1;i<=28;i++)stations.push(mix(start,a-arc,i/28))
      for(let i=1;i<=44;i++)stations.push(a-arc*cos(PI*i/44))
    }
    for(let i=1;i<=24;i++)stations.push(mix(axle+arc,L,i/24))
    const edge=(u:number,v:number,offset=0):XYZ=>{
      const idx=Math.round(u*(stations.length-1)),z=stations[idx],top=deck(s,z)
      const low=(idx>=28&&idx<=72||idx>=100&&idx<=144)?arch(z):.145
      const y=mix(low,Math.max(low+.008,top[1]),v)
      return flank(z,y,s,offset+v**6*(width(z)-abs(flank(z,y,s)[0])))
    }
    if(A){
      // Preserve the exact wheel arches and leave the quarter duct open between them.
      sheet(body,72,26,(u,v)=>edge(u*72/(stations.length-1),v),s>0)
      sheet(body,stations.length-101,26,(u,v)=>edge((100+u*(stations.length-101))/(stations.length-1),v),s>0)
    }else sheet(body,stations.length-1,26,(u,v)=>edge(u,v),s>0)
    if(B) sheet(second,72,18,(u,v)=>{
      const z=mix(.56-.28*sin(PI*v),L-.01,u)
      const y=mix(max(.15,arch(z)*(abs(z-axle)<arc?1:0)),deck(s,z)[1],v)
      return flank(z,y,s,.012)
    },s>0)
    sheet(black,stations.length-1,4,(u,v)=>{
      const p=edge(u,0,-v*.35)
      if(A)p[1]-=.108*v
      return p
    })
    for(const a of [-axle,axle]){
      const path:XYZ[]=[]
      for(let i=0;i<=40;i++){
        const angle=PI*i/40
        path.push(flank(a-arc*cos(angle),R+arc*sin(angle),s,.002))
      }
      pipe(body,.008,path,true)
    }
    sheet(carbon,48,8,(u,v)=>[s*(W-(A?.168:.186)+(A?.188:.17)*v-.048*sin(PI*u)),.109+.052*v*v+.075*u**6,mix(-.96,.94,u)])
    sheet(body,36,8,(u,v)=>flank(mix(-.95,.91,u),.14+v*(.048+.135*u**5),s,.038*(1-v)))
    const sidePath=(ps:number[][],out=.012)=>ps.map(([z,y])=>flank(z,y,s,out))
    const seam=A?sidePath([[-.85,.697],[-.78,.49],[-.62,.231],[.095,.227],[.10,.39],[.04,.58],[.10,.68]],.004):sidePath([[-.86,.647],[-.78,.43],[-.62,.224],[.21,.206],[.405,.41],[.56,.63]],.004)
    for(let i=0;i<seam.length-1;i++){
      const a=seam[i],b=seam[i+1]
      pipe(black,.0025,Array.from({length:13},(_,k)=>flank(mix(a[2],b[2],k/12),mix(a[1],b[1],k/12),s,.003)),true)
    }
    pipe(A?satinDark:alloy,.012,sidePath([[.24,.608],[.37,.61]],.02))
    if(A){
      // An actual quarter-panel opening bounded by a continuous painted
      // shoulder, dark return walls, and a recessed radiator.
      const start=-axle+arc, end=axle-arc
      const zz=[start,start+.045,.075,.16,.34,.64,.85,end-.04,end]
      const bottom=[R,.145,.439,.284,.220,.218,.283,.50,R]
      const top=[R,.145,.439,.605,.669,.697,.705,.50,R]
      for(let j=1;j<zz.length;j++){
        const duct=j>=3&&j<=7
        const point=(u:number,v:number,recess=0):XYZ=>{
          const z=mix(zz[j-1],zz[j],u), y=mix(mix(bottom[j-1],bottom[j],u),mix(top[j-1],top[j],u),v)
          return flank(z,y,s,-recess)
        }
        const band=(u:number,v:number,upper:boolean):XYZ=>{
          const z=mix(zz[j-1],zz[j],u), upperY=deck(s,z)[1]
          const baseY=j===1?mix(R,.145,u):j===zz.length-1?mix(.145,R,u):.145
          const low=upper?mix(top[j-1],top[j],u):baseY
          const high=upper?upperY:mix(bottom[j-1],bottom[j],u)
          const y=mix(low,high,v)
          const offset=upper?v**6*(width(z)-abs(flank(z,y,s)[0])):0
          return flank(z,y,s,offset)
        }
        sheet(body,12,8,(u,v)=>band(u,v,false),s>0)
        sheet(body,12,12,(u,v)=>band(u,v,true),s>0)
        if(duct){
          sheet(frontCarbon,12,5,(u,v)=>point(u,1,.19*v))
          sheet(frontCarbon,12,5,(u,v)=>point(u,0,.19*v))
          sheet(radiator,12,8,(u,v)=>point(u,v,.19),s>0,[zz[j-1]*.8,0,zz[j]*.8,.48])
        }
      }
      // Upper shoulder V12 quarter-intake duct behind side glass
      sheet(honey,14,6,(u,v)=>{
        const z=mix(.48,.94,u)
        return [s*(width(z)-.145-.03*v),mix(.73,.82,v)+.03*u,z]
      },s>0)
      sheet(carbon,16,5,(u,v)=>{
        const z=mix(.46,.96,u)
        const y=.79+.035*u+.045*v
        return [s*(width(z)-.08-.08*v+.025*sin(PI*u)),y,z]
      },s>0)
    }else{
      sheet(black,36,14,(u,v)=>{
        const z=mix(.41,.92,u)
        const h=sin(PI*u)**.58
        return flank(z,.415+.09*u+(v-.5)*.505*h,s,.013)
      })
      if(B){
        const arc:XYZ[]=[]
        for(let i=0;i<=64;i++){
          const t=PI*i/64
          arc.push(flank(.28+.465*sin(t),.477-.262*cos(t),s,.054))
        }
        pipe(alloy,.018,arc,true)
        pipe(alloy,.013,Array.from({length:26},(_,i)=>flank(mix(-.83,.285,i/25),.216,s,.048)),true)
      }
      else {
        for(const k of sides)sheet(k===1?body:carbon,32,6,(u,v)=>{
          const z=mix(.34,.92,u),h=sin(PI*u)**.58
          return flank(z,.415+.09*u+k*(.25*h+.055*v),s,.014+.054*h*(1-v))
        })
        for(let i=0;i<9;i++){
          const z=.56+i*.039
          pipe(rim,.003,[flank(z,.34,s,.021),flank(z,.45,s,.019),flank(z,.59,s,.02)],true)
        }
      }
    }
  }
  const frontClearance = A ? .80 : .09
  box(black,0,.19,(frontClearance-.09)/2,1.36,.15,2*L-frontClearance-.09)

  for(const s of sides){
    if (A && s < 0) {
      // The hood ends in a projecting painted nose. A continuous open throat runs
      // underneath it, then pinches shut where the bumper wraps into the fender.
      // Each station is [half width, upper opening height, lower height, upper reach, lower reach].
      const profile = [
        [0, .335, .156, .065, .018], [.29, .337, .153, .063, .020],
        [.405, .342, .174, .055, .028], [.68, .359, .174, .027, .035],
        [.79, .344, .182, .015, .034], [.89, .329, .213, .004, .023],
        [.967, .270, .268, 0, 0], [1, .261, .261, 0, 0],
      ]
      const fasciaPoint=(sign:number,x:number,y:number,reach:number):XYZ=>{
        const top=deck(x,-L), vy=T.MathUtils.clamp((y-.145)/(top[1]-.145),0,1)
        const sideX=abs(flank(-L,y,1)[0])
        return [sign*(top[0]-(width(-L)-sideX)*x**5*(1-vy**6)),y,top[2]-reach]
      }
      for (const sign of sides) {
        for(let i=1;i<profile.length;i++){
          const a=profile[i-1], b=profile[i]
          const val=(n:number,u:number)=>mix(a[n],b[n],u)
          function station(u:number,v:number,inset=0):XYZ {
            const x=val(0,u), mid=(val(1,u)+val(2,u))*.5
            // Reveal the floor and the ceiling in the opening. The duct tapers
            // toward the radiator and seals at its outer end.
            const depth=.31*(1-sstep(.90,.982,x))
            const y=mix(mix(val(2,u),val(1,u),v),mid,inset*.48)
            return fasciaPoint(sign,x,y,mix(val(4,u),val(3,u),v)-inset*depth)
          }
          sheet(body,10,8,(u,v)=>{
            const x=val(0,u), top=deck(x,-L)
            return fasciaPoint(sign,x,mix(val(1,u),top[1],v),val(3,u)*(1-v)+.008*min(v/.22,(1-v)/.78)*(1-x*x))
          },sign>0)
          sheet(i>=3?body:carbon,10,6,(u,v)=>{
            const x=val(0,u)
            return fasciaPoint(sign,x,mix(.128+.017*x*x,val(2,u),v),val(4,u)*v+.023*sin(PI*v)*(1-x))
          },sign>0)
          if(i<profile.length-1){
            sheet(ductLining,10,8,(u,v)=>station(u,1,v))
            sheet(ductLining,10,8,(u,v)=>station(u,0,v))
            sheet(radiator,10,5,(u,v)=>station(u,v,1),sign>0,[a[0]*.49,0,b[0]*.49,.18])
            // A single raked airfoil leaves the radiator and both duct walls visible.
            sheet(frontCarbon,10,4,(u,v)=>station(u,.39+.07*v,.46+.36*v))
          }
          const splitter=(u:number,v:number,h:number):XYZ=>{
            const x=val(0,u)
            const lip=section(x,[0,.29,.405,.79,.97,1],[.085,.086,.046,.097,.108,.025])
            return fasciaPoint(sign,x,.108+.026*x**3+.018*v+h,mix(lip,-.19,v))
          }
          sheet(frontCarbon,10,6,(u,v)=>splitter(u,v,0))
          sheet(black,10,2,(u,v)=>splitter(u,0,-.014*v))
        }
        // Small, set-back vertical supports frame the center duct without
        // visually splitting the painted nose into separate vertical bars.
        sheet(carbon,6,6,(u,v)=>fasciaPoint(sign,.255+.094*(1-v)+.014*u,mix(.166,.299,v),-.093+.080*u))
        // The body-color outer return meets the black splitter at a crisp edge.
        // Lower corner blade sweeps back into the quarter panel ahead of the wheel.
        sheet(carbon,22,4,(u,v)=>{
          const z=mix(-L+.012,-axle-R-.045,u)
          return flank(z,.135+.065*u+.022*v,sign,.012+.055*(1-v)*sin(PI*u))
        },sign>0)
      }
    } else {
      sheet(body,112,18,(u,v)=>{
        const x=2*u-1,top=deck(x,s*L),y=mix(.145,top[1],v)
        const border=abs(flank(s*L,y,1)[0])
        return [top[0]-Math.sign(x)*(width(L)-border)*abs(x)**5*(1-v**6),y,top[2]]
      },s<0)
      sheet(black,76,8,(u,v)=>{
        const x=2*u-1
        return [x*W*.894,.094+.032*abs(x)**4+.04*v*v,endZ(s*L,x)-s*(v*.41-.075)]
      })
    }
    const mask=(sign:number,a:number,b:number,lo:number,hi:number,mat:Mat)=>{
      sheet(mat,36,12,(u,v)=>{
        const x=mix(a,b,u)
        const t=A?min(1,u*5,(1-u)*7):sin(PI*u)**.31
        return [sign*x*width(L),mix(lo,hi,.5+(v-.5)*t),endZ(s*L,x)+s*.012]
      })
    }
    for(const sign of sides){
      if(s<0){
        const chin=(x:number,y:number,d:number):XYZ=>[sign*x*width(L),y,endZ(-L,x)-d]
        if(!A){
          mask(sign,B?.32:-.01,.957,.136,B?.383:.373,black)
          sheet(carbon,40,8,(u,v)=>chin(.018+.94*u,.133+.024*v+.03*u**5,.01+.075*v))
          for(let i=0;i<8;i++){
            const y=.167+i*.024
            pipe(carbon,.0035,Array.from({length:15},(_,j)=>chin((B?.392:.13)+(B?.51:.75)*j/14,y,.019)))
          }
          for(let i=0;i<3;i++){
            const x=.53+i*.104
            pipe(carbon,.009,[[sign*x*width(L),.16,endZ(-L,x)-.02],[sign*(x+.075)*width(L),.345,endZ(-L,x+.075)-.02]])
          }
        }
      }else{
        mask(sign,-.001,.965,.18,.664,A?honey:black)
        const lip=(x:number,y:number,d:number):XYZ=>[sign*x*width(L),y,endZ(L,x)+d]
        if(!A){
          for(let j=0;j<10;j++) pipe(rim,.003,Array.from({length:13},(_,i)=>lip(.25+.606*i/12,.285+.021*j,.017)))
        }
        sheet(body,38,8,(u,v)=>lip(.23+.7*u,.21+.038*v+.042*u**4,.02+.036*v))
        sheet(carbon,42,6,(u,v)=>lip(.05+.87*u,.481+.026*v+.043*u**3,.025+.04*v))
        if(A)pipe(body,.015,[lip(.24,.233,.036),lip(.373,.482,.06),lip(.868,.514,.056)])
        pipe(stop,.007,[lip(.63,.269,.04),lip(.8,.287,.043)])
        const fins=A?6:5
        for(let i=0;i<fins;i++){
          const x=.10+i*(A?.14:.16)
          box(A?carbon:black,sign*x,.185,endZ(L,x)-.15,.022,A?.235:.208,A?.43:.39).rotation.x=.19
        }
      }
    }
  }
  if(B){
    oval(black,0,.353,-L,.241,.251,.037)
    box(black,0,.22,-L,.44,.16,.046)
    const horse:XYZ[]=[]
    for(let i=0;i<=24;i++)horse.push([.239*cos(i*PI/24),.36+.246*sin(i*PI/24),-L-.035])
    horse.unshift([.203,.135,-L-.035]);horse.push([-.203,.135,-L-.035],[.203,.135,-L-.035])
    pipe(alloy,.017,horse)
    for(let i=-6;i<=6;i++)box(disc,i*.032,.311,-L-.039,.004,.33,.004)
    oval(stop,0,.523,-L-.05,.062,.031,.011)
  }else if(A){
    const badge=deck(0,-L+.16,.003)
    const badgeOuter=part(new T.CylinderGeometry(.031,.030,.003,5),goldCrest,...badge)
    badgeOuter.rotation.set(-.24,PI,0)
    const badgeInner=part(new T.CylinderGeometry(.025,.024,.0035,5),black,badge[0],badge[1]+.002,badge[2])
    badgeInner.rotation.copy(badgeOuter.rotation)
  }else{
    oval(alloy,0,.385,-L-.014,.048,.026,.012)
    pipe(trim,.006,[[-.033,.4,-L-.025],[0,.36,-L-.028],[.033,.4,-L-.025]])
  }
  for(const s of sides){
    const hood=(x:number,d:number,h=.012)=>deck(s*x,-L+d,h)
    if(!A)pipe(black,.0024,Array.from({length:25},(_,i)=>hood(.325+.23*i/24,.037+1.22*i/24,.002)),true)
    if(A){
      // A folded bonnet shut line runs across the nose and into the inside
      // corners of the lamps; the shoulder break opens toward the windshield.
      const line=[[0,.323],[.15,.323],[.20,.292],[.37,.286],[.465,.295]]
      pipe(black,.0019,line.map(([x,d])=>hood(x,d,.0026)))
      pipe(black,.0019,Array.from({length:34},(_,i)=>hood(mix(.674,.605,i/33),mix(.568,1.29,i/33),.0022)),true)
      const optic=(x:number,v:number,depth:number):XYZ=>{
        const [front,back]=lampBounds(x)
        const p=hood(x,mix(front,back,v),.0001)
        p[1]-=depth
        return p
      }
      for(let j=1;j<lampWidths.length;j++){
        const x=(u:number)=>mix(lampWidths[j-1],lampWidths[j],u)
        sheet(satinDark,12,4,(u,v)=>optic(x(u),0,v*.039))
        sheet(satinDark,12,4,(u,v)=>optic(x(u),1,v*.039))
        sheet(ductLining,12,10,(u,v)=>optic(x(u),v,.039),s>0)
        sheet(lampCover,12,10,(u,v)=>optic(x(u),v,-.0015),s>0)
      }
      pipe(led,.0055,[optic(.516,.61,.009),optic(.562,.27,.009),optic(.623,.27,.009)])
      pipe(led,.004,[optic(.562,.27,.009),optic(.590,.77,.009)])
      for(const x of [.673,.741,.804]){
        const p=optic(x,.48,.024)
        const bezel=oval(rim,...p,.029,.023,.015)
        bezel.rotation.x=-.66
        oval(mirrorGlass,p[0],p[1]+.006,p[2]-.006,.021,.016,.012).rotation.x=-.66
      }
      // Low, straight ram-air slots, each with a shadowed recess and a painted blade.
      const slot=(u:number,v:number)=>hood(.12+.244*u,.163+.031*u+(.055-.021*u)*v,.003)
      sheet(ductLining,24,4,slot)
      pipe(frontCarbon,.002,Array.from({length:12},(_,i)=>slot(i/11,1)),true)
      pipe(btnAmber,.004,[flank(-1.86,.481,s,.006),flank(-1.953,.49,s,.006)])
    }else if(H){
      const [x,y,z]=hood(.78,.476,-.024)
      oval(black,x,y,z,.114,.063,.286).rotation.x=-.39
      for(let i=0;i<3;i++){
        const dz=(i-1)*.131
        oval(alloy,x,y+.05+.39*dz,z+dz,.052,.046,.06)
        oval(black,x,y+.071+.39*dz,z+dz-.026,.044,.026,.051)
        oval(led,x,y+.086+.39*dz,z+dz-.036,.026,.018,.034)
      }
    }else{
      sheet(black,20,8,(u,v)=>hood(.456+.432*u,.035+.073*u+.215*v,.014))
      for(let i=0;i<4;i++)sheet(led,8,4,(u,v)=>hood(.49+.091*i+.067*u,.088+.021*i+.073*v,.025))
    }
    const rear=(x:number,y:number,h=.029):XYZ=>[x*s*width(L),y,endZ(L,x)+h]
    if(A){
      for(let i=0;i<3;i++){
        const x=.41+i*.163
        pipe(tail,.014,[rear(x,.552),rear(x+.074,.606),rear(x+.152,.606)])
        pipe(tail,.012,[rear(x+.074,.606),rear(x,.646)])
      }
    }else for(let i=0;i<(H?3:2);i++){
      const [x,y,z]=rear(.824-i*(H?.166:.224),.543-i*.016)
      const r=H?.063:.085
      oval(black,x,y,z,r+.023,r+.023,.036)
      ring(alloy,x,y,z+.03,r+.011,.006)
      ring(tail,x,y,z+.041,r-.009,.013)
      oval(stop,x,y,z+.039,r*.51,r*.51,.012)
    }
    for(let i=0;i<4;i++){
      const z=axle-.22+i*.092
      pipe(carbon,.014,[deck(.64*s,z,.012),deck(.74*s,z+.024,.012),deck(.84*s,z+.04,.012)],true)
    }
  }
  box(stop,0,.673,L+.013,.592,.018,.014)
  oval(alloy,0,.595,L+.026,.078,.025,.014)

  // Outer glazing faces outwards; a subtle inside-facing curved windshield layer
  // adds realistic tint, top sunstrip and gentle reflections while keeping the road clear.
  const rw=H?.49:B?.59:.55, bw=H?.745:A?.766:.807
  const roofGlass=carbon.clone()
  roofGlass.roughness=.15
  const belt=(z:number)=>A?section(z,[nose,-.58,.42,back],[spine(nose)-.012,.720,.776,.796]):spine(z)-.034
  const cabin=(x:number,z:number):XYZ=>{
    const blend=z<-.21?(z+.21)/(nose+.21):z>.44?(z-.44)/(back-.44):0
    const b=max(0,min(1,blend))
    if(A){
      const f=abs(x), f2=x*x
      const crown=roof+.008-.058*f**2.4-.014*min(1,abs(z-.09)/.38)*(1-b)
      const bow=sin(PI*b)
      const y=mix(crown,belt(z),b**1.38)+bow*(.013+.030*(1-f2))
      const wrap=z<.3 ? (.060+.183*b)*f2 : -(.042+.085*b)*f2
      return [x*mix(.523-.013*sstep(.10,.44,z),bw,b),y,z+wrap-.052*bow*(1-f2)]
    }
    const y=mix(roof-.017*((z-.12)/.34)**2*(1-b)**4-.059*x**4,spine(z)-.01,A?b**1.17:b**1.55)+.022*(1-x*x)*sin(PI*b)
    return [x*mix(rw,bw,b),y,z+.182*x*x*b*(z<0?1:-1)]
  }
  for(const [l,r,m] of [[nose,-.21,glass],[-.21,.44,H?carbon:body],[.44,back,glass]] as const){
    sheet(A&&l===-.21?roofGlass:m,32,18,(u,v)=>cabin(2*u-1,mix(l,r,v)),true)
    if(l===nose){
      // Inside-facing curved windshield: normals point into cockpit toward driver eyes
      sheet(innerGlass,32,18,(u,v)=>{
        const p=cabin(2*u-1,mix(l,r,v))
        return [p[0],p[1]-.005,p[2]+.004]
      },false)
    }
    for(const s of sides){
      const path:XYZ[]=[]
      for(let i=0;i<=16;i++)path.push(cabin(s,mix(l,r,i/16)))
      if(A){
        // Painted roof cant rail flanks the inset glass. The narrow black frit
        // stays on the glass side and the pillar broadens toward the cowl.
        sheet(body,32,6,(u,v)=>{
          const z=mix(l,r,u), p=cabin(s,z), width=l===nose?mix(.037,.023,u):.023
          return [p[0]+s*width*v,p[1]-.018*v*v,p[2]+.016*v]
        },s>0)
        pipe(black,.0045,path,true)
      }else pipe(B?alloy:H?carbon:body,B?.018:.024,path,true)
      // Interior matte black Alcantara A-pillar & roof rail liner for cockpit realism
      if(l===nose||l===-.21){
        pipe(alcantara,.025,path.map(p=>[p[0]-s*.019,p[1]-.016,p[2]+.016] as XYZ),true)
      }
      sheet(l===.44?(A?glass:B?second:body):glass,36,15,(u,v)=>{
        const z=mix(l,r,u),p=cabin(s,z)
        return [mix(s*bw,p[0]+(A?s*.030:0),v)+s*(A?.020:.036)*sin(PI*v),mix(belt(z),p[1]-(A?.012*v:0),v),p[2]]
      },s>0)
      if(l!==.44){
        sheet(sideInnerGlass,24,12,(u,v)=>{
          const z=mix(l,r,u),p=cabin(s,z)
          return [mix(s*bw,p[0],v)+s*(.036*sin(PI*v)-.005),mix(belt(z),p[1],v),p[2]]
        },s<0)
      }
    }
  }
  if(A)for(const sign of sides){
    // The shoulder rises into a flying buttress. Its dark inner wall and
    // open underside frame the quarter glass and the louvred engine cover.
    const sail=(u:number,v:number):XYZ=>{
      const z=mix(.44,L-.50,u), rail=cabin(sign,.44)
      const shoulderX=.81+.10*u, inboard=mix(abs(rail[0])+.024,.79,sstep(0,1,u))
      const low=deck(sign*shoulderX/width(z),z)[1]
      const high=mix(rail[1]-.010,low+.010,u*(2-u))
      return [sign*mix(shoulderX,inboard,v),mix(low,high,v)+.015*sin(PI*v)*(1-u),mix(z,rail[2]+(L-.50-rail[2])*u,v)]
    }
    sheet(body,48,14,sail,sign>0)
    sheet(carbon,48,5,(u,v)=>{
      const p=sail(u,1);p[0]-=sign*.048*v;p[1]-=.078*v*(1-u);return p
    },sign<0)
    sheet(body,64,5,(u,v)=>{
      const z=mix(nose,back,u), p=cabin(sign,z)
      const y=mix(spine(z)-.04,belt(z),v)
      return [sign*mix(.855,bw,v),y,p[2]]
    },sign>0)
    pipe(satinDark,.005,Array.from({length:34},(_,i)=>{
      const z=mix(nose,back,i/33), p=cabin(sign,z)
      return [sign*bw,belt(z),p[2]] as XYZ
    }),true)
  }
  for(const z of [nose,-.21,.44,back])pipe(black,A?.006:.014,[-1,-.5,0,.5,1].map(x=>cabin(x,z)),true)
  // Interior roof header liner & slim frameless rear-view mirror tucked high above road sightline
  pipe(alcantara,.022,[-1,-.5,0,.5,1].map(x=>{const p=cabin(x,-.21);return [p[0],p[1]-.018,p[2]+.01] as XYZ}),true)
  pipe(black,.007,[[0,roof-.02,-.23],[0,roof-.054,-.28]])
  const rvmHousing=box(alcantara,0,roof-.056,-.288,.172,.04,.016)
  rvmHousing.rotation.set(.07,-.14,0)
  const rvmFace=box(mirrorGlass,.001,roof-.056,-.278,.162,.032,.003)
  rvmFace.rotation.set(.07,-.14,0)

  // Twin parked curved aero windshield wipers hugging the base of the curved windshield
  const wPt=(x:number,dz:number,lift=.009):XYZ=>{
    const p=cabin(x,nose+dz)
    return [p[0],p[1]+lift,p[2]-.006]
  }
  // Driver-side wiper assembly
  part(new T.CylinderGeometry(.012,.015,.014,10),black,...wPt(-.05,.02,.008))
  pipe(black,.0055,[wPt(-.05,.02,.014),wPt(-.24,.082,.015),wPt(-.44,.114,.014)],true)
  pipe(satinDark,.0072,Array.from({length:9},(_,i)=>wPt(mix(-.16,-.78,i/8),mix(.078,.134,i/8),.010)),true)
  // Passenger-side wiper assembly
  part(new T.CylinderGeometry(.012,.015,.014,10),black,...wPt(.56,.02,.008))
  pipe(black,.0055,[wPt(.56,.02,.014),wPt(.38,.066,.014),wPt(.20,.088,.013)],true)
  pipe(satinDark,.0072,Array.from({length:9},(_,i)=>wPt(mix(.66,-.02,i/8),mix(.052,.094,i/8),.010)),true)

  for(const s of sides){
    if(A){
      // Sharp angular hexagonal Lamborghini SVJ side mirror on sculpted aero twin-stem stalk
      pipe(satinDark,.017,[[s*.791,.729,-.70],[s*.942,.731,-.69],[s*.967,.843,-.699]])
      const mirrorFace=(u:number,v:number):XYZ=>{
        const x=mix(-1,1,u),y=mix(-1,1,v)
        return [s*(1.023+.109*x),.872+.039*y-.006*x,-.674+.011*x]
      }
      const rimPoints=[[-.93,-.74],[-.69,-1],[.76,-1],[1,-.48],[.97,.63],[.67,1],[-.75,.93],[-1,.37]]
      for(let i=0;i<rimPoints.length;i++){
        const a=rimPoints[i],b=rimPoints[(i+1)%rimPoints.length]
        const surface=(u:number,v:number):XYZ=>{
          const x=mix(a[0],b[0],u),y=mix(a[1],b[1],u)
          const scale=section(v,[0,.46,.80,1],[1,1.05,.80,.35])
          const p=mirrorFace((1+x*scale)/2,(1+y*scale)/2)
          p[2]-=.132*v;p[1]+=.008*v;return p
        }
        sheet(i>=3&&i<=6?body:satinDark,4,8,surface,s>0)
        sheet(mirrorGlass,5,4,(u,v)=>mirrorFace((1+v*mix(a[0],b[0],u))*.5,(1+v*mix(a[1],b[1],u))*.5))
        sheet(satinDark,5,3,(u,v)=>{
          const p=surface(u,1)
          return [mix(s*1.023,p[0],v),mix(.880,p[1],v),p[2]]
        })
      }
    }else{
      pipe(carbon,.021,[[s*.778,.741,-.694],[s*.977,H?.965:.837,-.73],[s*1.057,H?1:.846,-.703]],H)
      const my=H?1.015:.86
      oval(H?carbon:body,s*1.072,my,-.697,.139,.05,.075).rotation.z=s*(H?.32:.08)
      oval(alloy,s*1.072,my,-.65,.11,.037,.036).rotation.z=s*(H?.32:.08)
    }
    // Sport bucket seats & bolsters
    oval(alcantara,s*.364,.608,.295,.253,.392,.112).rotation.x=.16
    oval(black,s*.364,.913,.346,.165,.142,.082)
    for(const j of sides)oval(carbon,s*.364+j*.184,.554,.229,.073,.292,.109)
    pipe(A?caliperMat:trim,.007,[[s*.274,.438,.18],[s*.274,.746,.206],[s*.326,.839,.243]])
    // Dark padded driver/passenger inner door cards covering the interior door sill
    // completely from seated view, with sculpted armrest, slim red inset & alloy handle
    sheet(alcantara,10,10,(u,v)=>{
      const z=mix(nose+.12,.36,u)
      const yTop=spine(z)-.018+.028*sstep(-.55,.25,z)
      const y=mix(.26,yTop,v)
      const bulge=.055*sin(PI*v)
      return [s*(bw-.055-bulge),y,z]
    },s<0)
    // Top padded window-sill cap wrapping smoothly over the outer door edge
    sheet(dashMat,10,4,(u,v)=>{
      const z=mix(nose+.12,.36,u)
      const yTop=spine(z)-.018+.028*sstep(-.55,.25,z)
      return [s*mix(bw-.055,bw+.015,v),yTop+.012*sin(PI*v),z]
    },s<0)
    // Padded leather door armrest bolster
    box(leather,s*(bw-.122),.585,-.18,.072,.058,.64)
    // Slim red stitched leather door inset accent strip & satin-alloy interior door handle
    pipe(A?caliperMat:trim,.0065,[[s*(bw-.104),.675,-.62],[s*(bw-.104),.698,.24]])
    box(A?caliperMat:trim,s*(bw-.096),.648,-.28,.014,.026,.46)
    box(satinDark,s*(bw-.106),.652,-.42,.018,.034,.115)
    pipe(alloy,.0065,[[s*(bw-.118),.654,-.46],[s*(bw-.122),.654,-.38]])
  }

  // ---- Black Stitched Multi-Tier Dashboard & Cockpit Controls ----
  // Sculpted stitched Alcantara/leather upper dash pad sweeping to windshield base
  sheet(dashMat,24,10,(u,v)=>{
    const x=mix(-.74,.74,u)
    const z=mix(nose+.03,-.585,v)
    const archH=.018*(1-(x/.74)**2)
    const y=mix(.655,.762,v**.85)+archH-.014*bell((x+.35)/.22)*(1-v)
    return [x,y,z]
  },true)
  // Recessed dark windshield defroster louver channel
  box(black,0,.692,nose+.16,.96,.014,.055)
  // Front overhanging stitched dash brow roll & contrast double-stitch seam
  pipe(alcantara,.017,Array.from({length:17},(_,i)=>{
    const x=mix(-.73,.73,i/16)
    return [x,.755+.016*(1-(x/.73)**2),-.58] as XYZ
  }),true)
  pipe(A?caliperMat:trim,.0032,Array.from({length:17},(_,i)=>{
    const x=mix(-.72,.72,i/16)
    return [x,.768+.016*(1-(x/.72)**2),-.576] as XYZ
  }),true)
  // Lower dash fascia, passenger carbon inlay & dark footwell enclosure
  box(leather,0,.648,-.735,1.46,.20,.32)
  box(alcantara,0,.38,-.78,1.42,.34,.36)
  box(carbon,.41,.695,-.574,.52,.054,.022)
  pipe(A?caliperMat:trim,.0028,[[.15,.722,-.562],[.67,.722,-.562]])
  // Angular hexagonal HVAC vents (left outer, twin center stack, right outer)
  const addHexVent=(vx:number,vy:number,vz:number,sx=.052,sy=.036,pitch=0)=>{
    const frame=part(new T.CylinderGeometry(1,1,.022,6),satinDark,vx,vy,vz)
    frame.rotation.set(PI/2+pitch,0,0)
    frame.scale.set(sx,1,sy)
    const core=part(new T.CylinderGeometry(.82,.82,.024,6),black,vx,vy,vz+.002)
    core.rotation.set(PI/2+pitch,0,0)
    core.scale.set(sx,1,sy)
    for(const li of [-1,0,1]){
      const slat=box(satinDark,vx,vy+li*sy*.34,vz+.011,sx*1.32,.0038,.006)
      slat.rotation.x=pitch
    }
  }
  addHexVent(-.60,.705,-.582,.048,.034,-.08)
  addHexVent(-.062,.744,-.596,.045,.030,-.22)
  addHexVent(.062,.744,-.596,.045,.030,-.22)
  addHexVent(.58,.705,-.582,.048,.034,-.08)

  // Angular stitched instrument binnacle hood & recessed digital TFT cluster
  sheet(dashMat,16,8,(u,v)=>{
    const a=mix(PI,0,u)
    const cx=-.35+.175*cos(a)
    const cy=.744+.118*sin(a)**.75
    const cz=mix(-.78,-.585,v)+.020*sin(a)*v
    return [cx,cy,cz]
  },true)
  pipe(A?caliperMat:trim,.0028,Array.from({length:15},(_,i)=>{
    const a=mix(PI,0,i/14)
    return [-.35+.175*cos(a),.746+.119*sin(a)**.75,-.584+.020*sin(a)] as XYZ
  }),true)
  const clusterBezel=box(satinDark,-.35,.796,-.626,.264,.116,.024)
  clusterBezel.rotation.x=-.14
  const clusterScreen=box(clusterMat,-.35,.796,-.614,.246,.100,.006)
  clusterScreen.rotation.x=-.14
  // Animated glowing tachometer needle centered inside the TFT display
  const needle=sub(group,-.35,.792,-.606)
  needle.name='Needle'
  needle.rotation.x=-.14
  target=needle
  box(caliperMat,0,.017,0,.0034,.036,.003)
  part(new T.CylinderGeometry(.007,.007,.005,12),satinDark,0,0,.001).rotation.x=PI/2
  target=group

  // ---- Sloping Supercar Centre Console, Infotainment & Fighter-Jet Switches ----
  const cY=(z:number)=>z<-.21?mix(.728,.582,(z+.60)/.39):mix(.582,.515,(z+.21)/.39)
  // Sculpted wide carbon centre tunnel sloping cleanly from dash stack to armrest
  sheet(carbon,6,12,(u,v)=>{
    const x=mix(-.128,.128,u)
    const z=mix(-.60,.18,v)
    return [x,cY(z),z]
  },true)
  box(alcantara,0,.44,-.22,.272,.24,.82)
  // Padded black stitched-leather side knee bolsters flanking centre tunnel
  for(const s of sides){
    sheet(dashMat,4,10,(u,v)=>{
      const z=mix(-.59,.18,v)
      return [s*(.128+.036*sin(PI*u)),cY(z)+.016-.085*u,z]
    },s>0)
    pipe(A?caliperMat:trim,.0032,[[s*.132,.734,-.58],[s*.132,.594,-.21],[s*.132,.528,.16]])
  }
  // Upper centre stack recessed TFT infotainment display mounted cleanly ON TOP of console slope
  const infZ=-.528, infBase=cY(infZ)
  const infBezel=box(satinDark,0,infBase+.010,infZ,.196,.098,.014)
  infBezel.rotation.x=-1.18
  const infScreen=box(consoleMat,0,infBase+.016,infZ+.003,.178,.084,.005)
  infScreen.rotation.x=-1.18
  // Middle bank of 6 machined fighter-jet toggle switches with backlit micro-LEDs
  const swZ=-.435, swBase=cY(swZ)
  const swPlate=box(satinDark,0,swBase+.007,swZ,.204,.044,.012)
  swPlate.rotation.x=-1.20
  for(let i=0;i<6;i++){
    const sx=-.078+i*.0312
    const guard=box(black,sx,swBase+.013,swZ,.015,.020,.012)
    guard.rotation.x=-1.20
    const toggle=part(new T.CylinderGeometry(.0030,.0044,.020,8),alloy,sx,swBase+.020,swZ+.002)
    toggle.rotation.x=.32
    const ledDot=box(i===0||i===5?caliperMat:i%2===0?btnAmber:btnWhite,sx,swBase+.017,swZ-.014,.009,.0035,.005)
    ledDot.rotation.x=-1.20
  }
  // Knurled satin-alloy rotary climate / telemetry dials flanking the red START cover
  const stZ=-.355, stBase=cY(stZ)
  for(const s of sides){
    const knob=part(new T.CylinderGeometry(.016,.018,.015,16),satinDark,s*.078,stBase+.011,stZ)
    knob.rotation.x=.36
    const rimRing=part(new T.TorusGeometry(.016,.0026,6,16),alloy,s*.078,stBase+.017,stZ+.002)
    rimRing.rotation.x=PI/2+.36
    const kLed=box(btnAmber,s*.078,stBase+.019,stZ-.004,.007,.003,.004)
    kLed.rotation.x=-1.20
  }
  // Iconic Lamborghini glossy red flip-up START ENGINE cover & drive-mode paddles
  const startBase=box(black,0,stBase+.008,stZ,.044,.012,.050)
  startBase.rotation.x=.36
  const startFlap=box(caliperMat,0,stBase+.016,stZ,.036,.014,.044)
  startFlap.rotation.x=.36
  for(const s of sides){
    const modeSw=box(alloy,s*.042,stBase+.011,stZ,.016,.010,.030)
    modeSw.rotation.x=.36
    const modeLed=box(s<0?btnAmber:btnWhite,s*.042,stBase+.018,stZ-.010,.010,.003,.005)
    modeLed.rotation.x=-1.20
  }
  // Lower gear selector / parking brake switch block
  const pkZ=-.270, pkBase=cY(pkZ)
  const parkPlate=box(satinDark,0,pkBase+.007,pkZ,.155,.012,.064)
  parkPlate.rotation.x=.35
  for(let i=-1;i<=1;i++){
    box(i===0?alloy:black,i*.038,pkBase+.014,pkZ,.024,.011,.030).rotation.x=.35
  }

  // ---- Tilted Steering Column, Fixed Carbon Paddles & Flat-Bottom Sports Wheel ----
  const steerCol=sub(group,-.35,.735,-.365)
  steerCol.rotation.x=.19
  target=steerCol
  // Slim steering column shroud tucked cleanly below TFT cluster sightline
  part(new T.CylinderGeometry(.032,.038,.23,14),alcantara,0,-.012,-.135).rotation.x=PI/2
  // Fixed column-mounted long forged-carbon paddle shifters (+ / -) with red top tips
  for(const s of sides){
    const pad=box(carbon,s*.108,.018,-.042,.034,.114,.007)
    pad.rotation.y=-s*.18
    const tip=box(caliperMat,s*.108,.066,-.037,.018,.013,.003)
    tip.rotation.y=-s*.18
    pipe(satinDark,.0055,[[s*.038,.010,-.082],[s*.114,.022,-.072]])
  }
  const steering=sub(steerCol,0,0,0)
  steering.name='Steering'
  target=steering
  // Sculpted flat-bottom black Alcantara sports rim with ergonomic 9 & 3 thumb grips
  const rimPts:T.Vector3[]=[]
  const rimN=48
  for(let i=0;i<=rimN;i++){
    const a=2*PI*i/rimN
    const r=.146-.004*bell((abs(sin(a))-.15)/.22)
    const rx=r*cos(a)
    const ry=max(-.120,r*sin(a))
    rimPts.push(new V(rx,ry,0))
  }
  part(new T.TubeGeometry(new T.CatmullRomCurve3(rimPts,true),56,.0175,10,true),alcantara)
  // Inner contrast stitch line tracing inside of wheel grip
  const stitchPts=rimPts.map(p=>new V(p.x*.88,p.y*.88,.006))
  part(new T.TubeGeometry(new T.CatmullRomCurve3(stitchPts,true),44,.0023,6,true),A?caliperMat:trim)
  // Crisp glossy red 12-o'clock centre stripe wrapped flush around top of wheel rim
  const stripePts:T.Vector3[]=[]
  for(let i=0;i<=8;i++){
    const a=PI/2+mix(-.095,.095,i/8)
    stripePts.push(new V(.146*cos(a),.146*sin(a),0))
  }
  part(new T.TubeGeometry(new T.CatmullRomCurve3(stripePts),10,.0186,10,false),caliperMat)
  // Sculpted left/right carbon spokes & split-V lower flat-bottom spoke
  for(const s of sides){
    const spMain=box(carbon,s*.086,.004,-.002,.108,.032,.014)
    spMain.rotation.z=s*.09
    const spTrim=box(alloy,s*.088,-.010,.005,.096,.006,.006)
    spTrim.rotation.z=s*.09
    // Thumb bolster pads at 10 & 2 o'clock
    oval(alcantara,s*.114,.078,.004,.016,.022,.018).rotation.z=-s*.55
    // Wheel-mounted control pods (tactile switches, scroll wheel & backlit buttons)
    const pod=box(satinDark,s*.086,.008,.010,.044,.032,.012)
    pod.rotation.z=s*.09
    // Metallic rotary thumb scroll / rocker switch
    part(new T.CylinderGeometry(.007,.007,.014,10),alloy,s*.078,.012,.017).rotation.z=PI/2
    // Backlit control micro-buttons
    box(btnWhite,s*.096,.015,.017,.011,.007,.004)
    box(btnAmber,s*.096,.002,.017,.011,.007,.004)
    box(s>0?caliperMat:btnWhite,s*.078,-.002,.017,.012,.007,.004)
    // Lower V-spoke legs
    pipe(carbon,.012,[[s*.024,-.034,-.002],[s*.042,-.112,-.001]])
    pipe(alloy,.0045,[[s*.018,-.042,.007],[s*.032,-.108,.006]])
  }
  box(carbon,0,-.110,0,.076,.022,.014)
  // Hexagonal black stitched airbag hub & Lamborghini bull shield emblem
  const hubCap=part(new T.CylinderGeometry(.054,.059,.028,6),alcantara,0,.002,.004)
  hubCap.rotation.set(PI/2,0,PI/6)
  const hubBezel=part(new T.TorusGeometry(.052,.0035,6,6),satinDark,0,.002,.018)
  hubBezel.rotation.z=PI/6
  const shieldOut=part(new T.CylinderGeometry(.018,.015,.006,6),A?goldCrest:trim,0,.004,.020)
  shieldOut.rotation.x=PI/2
  const shieldIn=part(new T.CylinderGeometry(.0135,.011,.007,6),black,0,.004,.021)
  shieldIn.rotation.x=PI/2
  box(A?goldCrest:trim,0,.005,.025,.009,.009,.003)
  batch(steering)
  batch(steerCol)
  target=group
  for(let i=0;i<7;i++){
    const z=back+.097+i*(L-back-.24)/7
    sheet(carbon,18,3,(u,v)=>deck((u-.5)*(.77+.19*i/7),z+.085*v,.013+.019*v))
  }
  if(H)oval(carbon,0,1.013,.7,.127,.143,.58)

  const rearWheelPoints:T.Object3D[]=[],exhaustPoints:T.Object3D[]=[]
  const wheels:T.Group[]=[],front:T.Group[]=[]
  for(const s of sides)for(const a of sides){
    const depth=a>0?.329:.279, f=depth/2
    const pivot=sub(group,s*(width(axle)-f-.015),R,a*axle)
    const hub=sub(pivot)
    hub.rotation.y=s*PI/2
    if(a<0)front.push(pivot)
    else rearWheelPoints.push(sub(group,pivot.position.x,0,a*axle))
    const corner=(a<0?'Front':'Rear')+(s<0?'Left':'Right')
    hub.name='Caliper'+corner
    const wheel=sub(hub)
    wheel.name='Wheel'+corner
    wheels.push(wheel)
    target=hub
    if(A){
      // Sculpted glossy red 6-piston Brembo/Lamborghini caliper mounted cleanly inboard
      const calSide=s*a
      for(let ci=-1;ci<=1;ci++){
        const ang=ci*.27
        const cBody=box(caliperMat,calSide*.172*cos(ang),.172*sin(ang),f-.054,.074,.086,.056)
        cBody.rotation.z=calSide*ang
      }
      // Recessed central caliper bridge, metallic logo bar & brake bleeder bolts
      box(satinDark,calSide*.178,0,f-.025,.036,.064,.014)
      box(alloy,calSide*.192,0,f-.023,.010,.112,.008)
      for(const by of [-.072,.072]){
        part(new T.CylinderGeometry(.007,.007,.014,8),alloy,calSide*.176,by,f-.024).rotation.x=PI/2
      }
    }else{
      box(trim,.153,0,f-.045,.077,.216,.044)
    }
    target=wheel
    const rimInset=A?.268:.247
    const profile=[[rimInset,-f],[R-.038,-f],[R-.014,-f+.011],[R,-f+.038],[R,f-.038],[R-.014,f-.011],[R-.038,f],[rimInset,f],[rimInset,-f]]
    part(new T.LatheGeometry(profile.map(([x,y])=>new T.Vector2(x,y)),64),tyre).rotation.x=PI/2
    for(const y of [-.057,0,.057])ring(black,0,0,y,R-.003,.003)
    ring(black,0,0,f,.303,.003)
    if(A){
      // Detailed SVJ forged stepped barrel, diamond-cut lip, 5-pair Y-spokes & red center-lock
      const forgedWheel=sub(wheel)
      forgedWheel.scale.set(1.085,1.085,1)
      target=forgedWheel
      const barrelProfile=[[.245,f+.002],[.252,f+.004],[.250,f-.016],[.238,f-.032],[.232,-f+.024],[.245,-f+.020]]
      part(new T.LatheGeometry(barrelProfile.map(([x,y])=>new T.Vector2(x,y)),48),satinDark).rotation.x=PI/2
      ring(rim,0,0,f,.251,.011)
      ring(svjLip,0,0,f+.008,.249,.0045)
      // Carbon-ceramic cross-drilled & slotted brake rotor with alloy floating hat
      part(new T.CylinderGeometry(.218,.218,.020,48),disc,0,0,f-.081).rotation.x=PI/2
      part(new T.CylinderGeometry(.116,.116,.024,24),satinDark,0,0,f-.076).rotation.x=PI/2
      ring(alloy,0,0,f-.063,.115,.004)
      for(let i=0;i<10;i++){
        const bt=PI*2*i/10
        part(new T.CylinderGeometry(.006,.006,.008,6),alloy,.102*cos(bt),.102*sin(bt),f-.063).rotation.x=PI/2
      }
      for(let i=0;i<24;i++){
        const t=i*PI/12
        box(black,.186*cos(t),.186*sin(t),f-.07,.005,.022,.003).rotation.z=t+.55
      }
      for(let j=0;j<3;j++)for(let i=0;i<30;i++){
        const t=PI*2*(i+j*.35)/30,r=.138+j*.024
        part(new T.CircleGeometry(.0038,6),black,r*cos(t),r*sin(t),f-.07)
      }
      // 5 forged split-Y spoke pairs (10 razor-sharp tapered concave spokes)
      for(let i=0;i<5;i++){
        const t=2*PI*i/5
        const pt=(r:number,b:number,z:number):XYZ=>[r*cos(t+b),r*sin(t+b),f+z]
        // Central forged spoke root collar
        pipe(rim,.014,[pt(.052,0,-.028),pt(.105,0,-.020)])
        for(const j of sides){
          // Concave sculpted forged Y-spoke arm
          sheet(rim,4,6,(u,v)=>{
            const r=mix(.064,.248,v)
            const split=j*(.028+.245*v**1.65)
            const halfW=mix(.38,.073,v)*(u-.5)
            const z=mix(-.026,-.002,v)+.006*sin(PI*u)
            return pt(r,split+halfW,z)
          })
          // Crisp machined outer bevel spine along each Y-spoke leg
          pipe(svjLip,.0023,[pt(.068,j*.03,-.021),pt(.148,j*.115,-.012),pt(.245,j*.272,.001)])
          pipe(rim,.0085,[pt(.066,j*.028,-.025),pt(.146,j*.112,-.015),pt(.246,j*.27,-.002)])
        }
      }
      batch(forgedWheel)
      target=wheel
      // Concave forged hub bowl & red-anodized center-lock nut with gold Lamborghini cap
      part(new T.CylinderGeometry(.068,.062,.044,24),rim,0,0,f-.024).rotation.x=PI/2
      part(new T.CylinderGeometry(.054,.054,.014,12),alloy,0,0,f-.002).rotation.x=PI/2
      part(new T.CylinderGeometry(.031,.033,.018,6),satinDark,0,0,f+.006).rotation.x=PI/2
      ring(black,0,0,f+.016,.023,.005)
      part(new T.CylinderGeometry(.018,.018,.006,12),black,0,0,f+.017).rotation.x=PI/2
      part(new T.CylinderGeometry(.011,.011,.007,6),goldCrest,0,0,f+.019).rotation.x=PI/2
    }else{
      ring(rim,0,0,f,.252,.012)
      ring(alloy,0,0,f+.008,.248,.004)
      part(new T.CylinderGeometry(.214,.214,.019,48),disc,0,0,f-.081).rotation.x=PI/2
      ring(black,0,0,f-.07,.125,.005)
      for(let i=0;i<32;i++){
        const t=i*PI/16
        box(black,.184*cos(t),.184*sin(t),f-.07,.006,.019,.003).rotation.z=t+.6
      }
      const count=B?8:7
      for(let i=0;i<count;i++)for(const j of sides){
        const t=2*PI*i/count
        const spoke=(r:number,b:number,z:number):XYZ=>[r*cos(t+b),r*sin(t+b),f+z]
        sheet(rim,5,6,(u,v)=>spoke(.039+.214*v,j*(.047+v*v*.115)+(u-.5)*(.394-.307*v),-.024+.032*v+.009*sin(PI*u)))
        pipe(rim,.009,[spoke(.036,0,-.025),spoke(.145,j*.09,-.009),spoke(.25,j*.16,0)])
      }
      part(new T.CylinderGeometry(.062,.062,.048,24),rim,0,0,f-.023).rotation.x=PI/2
      part(new T.CylinderGeometry(.034,.034,.019,6),trim,0,0,f+.005).rotation.x=PI/2
      ring(black,0,0,f+.015,.021,.006)
      for(let i=0;i<5;i++){
        const t=PI*2*i/5
        part(new T.CylinderGeometry(.008,.009,.012,6),alloy,.045*cos(t),.045*sin(t),f).rotation.x=PI/2
      }
      for(let j=0;j<2;j++)for(let i=0;i<34;i++){
        const t=PI*2*(i+j*.5)/34,r=.148+j*.019
        part(new T.CircleGeometry(.004,6),black,r*cos(t),r*sin(t),f-.07)
      }
    }
    for(const r of [.264,.287,.311])ring(tyre,0,0,f,r,.0018)
    batch(wheel);batch(hub)
  }
  target=group
  const wing=sub(group,0,B?.795:H?1.054:.963,L-.296)
  for(const s of sides){
    if(B){
      target=wing
      box(alloy,s*.389,-.168,0,.052,.336,.083)
      target=group
    }
    else pipe(carbon,.028,[[s*.423,.697,L-.496],[s*.452,wing.position.y+.023,L-.144],[s*.452,wing.position.y+.057,L-.27],[s*.452,wing.position.y,L-.339]])
  }
  if(A){
    // SVJ ALA 2.0 central vertical carbon shark-fin spine joining engine deck to rear wing
    sheet(carbon,10,4,(u,v)=>{
      const z=mix(back+.22,L-.28,u)
      const base=deck(0,z)[1]
      const topY=mix(base+.04,wing.position.y+.015,u**.7)
      return [(v-.5)*.018,mix(base,topY,v),z]
    })
  }
  target=wing
  wing.name='Wing'
  const span=B?.739:W*.945
  for(const s of sides){
    sheet(B?body:carbon,32,16,(u,v)=>[span*(2*u-1),.052*(2*u-1)**4+.035*v*v+s*.022*sin(PI*v)**.55,(v-.5)*.291+.068*(2*u-1)**2])
    if(!B)box(carbon,s*span,.047,.065,.013,.113,.312).rotation.x=-.15
  }
  box(H?trim:B?second:carbon,0,.036,.135,span*1.88,.019,.026)
  batch(wing)
  target=group
  const fire=new T.MeshBasicMaterial({color:0x57abff,transparent:true,opacity:.83,blending:T.AdditiveBlending,depthWrite:false})
  const core=fire.clone()
  core.color.setHex(0xffecc4)
  const flames:T.Group[]=[]
  for(const s of sides)for(const j of A?[0]:sides){
    const x=s*(A?.138:H?.068:.117+j*.056),y=A?.486:H?.441+j*.066:.294
    const r=A?.088:H?.057:.046
    const tip=sub(group,x,y,L+.073)
    exhaustPoints.push(tip)
    target=tip
    for(const [m,scale,z] of [[alloy,1,-.053],[black,.844,-.049]] as const)
      part(new T.CylinderGeometry(r*scale,r*scale,.106,A?6:32),m,0,0,z).rotation.x=PI/2
    const flame=sub(tip)
    target=flame
    for(const [m,len] of [[fire,.56],[core,.32]] as const)
      part(new T.ConeGeometry(r*.83,len,12),m,0,0,len/2).rotation.x=PI/2
    flame.name='Flame'+flames.length
    flame.visible=false
    flames.push(flame)
  }
  batch(group)
  let time=0,flash=0,shift=false,aero=0
  return {
    group, rearWheelPoints,exhaustPoints,setPaint,setHeadlights,
    anchors:{
      chase:new V(0,2.33,L+3.95),hood:new V(0,.945,-1.16),
      cockpit:new V(-.34,roof-.175,.04),cinematicOffset:new V(5.2,3.2,5.2),lookHeight:.76
    },
    update(state){
      const dt=T.MathUtils.clamp(state.dt,0,.08)
      time+=dt
      for(let i=0;i<4;i++)wheels[i].rotation.z+=(i<2?1:-1)*state.speed*dt/R
      for(let i=0;i<2;i++)front[i].rotation.y=-state.steer*.43
      steering.rotation.z=-state.steer*1.65
      needle.rotation.z=2.33-4.66*min(1,state.rpm/spec.redline)
      const brake=max(state.brake,state.handbrake||state.braking?1:0)
      tail.emissiveIntensity=(lights?1:.45)+brake*3
      stop.emissiveIntensity=brake*5
      if(state.shifting&&!shift)flash=.139
      shift=state.shifting
      flash=max(0,flash-dt)
      for(let i=0;i<flames.length;i++){
        const f=flames[i]
        f.visible=state.boosting||flash>0
        if(f.visible)f.scale.z=(state.boosting?1:flash*5)*(.82+.18*sin(time*97+i*5))
      }
      aero=T.MathUtils.damp(aero,T.MathUtils.smoothstep(state.speed,18,43),5,dt)
      if(B)wing.position.y=.795+.196*aero
      wing.rotation.x=-(B?.34:H?.155:.044)*aero*(.25+.75*brake)
    },
    dispose(){
      group.removeFromParent()
      const mats=new Set<Mat>([second,fire,core,roofGlass,lampCover,ductLining,frontCarbon,radiator,caliperMat,svjLip,goldCrest,alcantara,satinDark,honey,dashMat,clusterMat,consoleMat,innerGlass,sideInnerGlass,mirrorGlass,btnAmber,btnWhite])
      group.traverse(o=>{
        if(o instanceof T.Mesh){o.geometry.dispose();mats.add(o.material)}
      })
      mats.forEach(m=>m.dispose())
      for(const t of [tex,honeyTex,stitchTex,clusterTex,consoleTex,innerGlassTex])t.dispose()
      group.clear()
    }
  }
}
