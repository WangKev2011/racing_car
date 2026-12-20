import * as T from 'three'

// Trace the reflected view ray against two ellipsoids in car space.
// The broad, soft silhouette models the low gloss of coarse aggregate.
export function roadFinish(material:T.MeshStandardMaterial, inverse:T.Matrix4, strength:number){
  material.onBeforeCompile = shader=>{
    shader.uniforms.carInverse={value:inverse}
    shader.uniforms.sheen={value:strength}
    shader.vertexShader='varying vec3 roadPoint;\n'+shader.vertexShader.replace('#include <begin_vertex>',
      '#include <begin_vertex>\n roadPoint=(modelMatrix*vec4(position,1.)).xyz;')
    shader.fragmentShader=`
      varying vec3 roadPoint;
      uniform mat4 carInverse;
      uniform float sheen;
      float hit(vec3 origin,vec3 dir,vec3 radii,vec3 center) {
        vec3 o=(origin-center)/radii;
        vec3 d=normalize(dir/radii);
        vec3 q=o+d*max(0.,-dot(o,d));
        return 1.-smoothstep(.42,1.68,dot(q,q));
      }
    `+shader.fragmentShader.replace('#include <opaque_fragment>',`
      vec3 pt=(carInverse*vec4(roadPoint,1.)).xyz;
      if(dot(pt,pt)<130.) {
        vec3 eye=(carInverse*vec4(cameraPosition,1.)).xyz;
        vec3 ray=normalize(pt-eye);
        ray.y=abs(ray.y);
        float occ=max(hit(pt,ray,vec3(1.14,.36,2.72),vec3(0.,.44,0.)),
                      hit(pt,ray,vec3(.85,.53,1.42),vec3(0.,.68,.1)));
        vec2 edge=max(abs(pt.xz)-vec2(.74,1.94),0.);
        vec2 wheel=(abs(pt.xz)-vec2(.87,1.36))*vec2(5.,6.);
        float ao=.92*exp(-dot(edge,edge)*6.);
        ao=max(ao,.99*exp(-dot(wheel,wheel)));
        outgoingLight *= (1.-ao)*(1.-sheen*occ*exp(-.032*dot(pt,pt)));
      }
      #include <opaque_fragment>`)
  }
}

