import * as T from 'three';
import { GLTFExporter } from 'three/examples/jsm/exporters/GLTFExporter.js';
import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';

export function finish(geometry) {
  const result = geometry.index ? geometry.toNonIndexed() : geometry;
  if (!result.attributes.uv) {
    const coords = new Float32Array(result.attributes.position.count * 2);
    result.setAttribute('uv', new T.BufferAttribute(coords, 2));
  }
  if (!result.attributes.normal) result.computeVertexNormals();
  return result;
}

export function xf(geometry, { p = [0, 0, 0], r = [0, 0, 0], s = [1, 1, 1] } = {}) {
  const matrix = new T.Matrix4().compose(
    new T.Vector3(...p),
    new T.Quaternion().setFromEuler(new T.Euler(r[0], r[1], r[2], 'YXZ')),
    new T.Vector3(...s),
  );
  const result = geometry.index ? finish(geometry) : finish(geometry.clone());
  return result.applyMatrix4(matrix);
}

export function tube(a, b, rTop, rBot, sides = 6, vScale = undefined) {
  const start = new T.Vector3(...a);
  const end = new T.Vector3(...b);
  const direction = end.clone().sub(start);
  const length = direction.length();
  const bark = vScale !== undefined;
  if (bark && length < 1e-4) return null;
  const geometry = new T.CylinderGeometry(rTop, rBot, length, sides, bark ? 2 : 1);
  if (bark) {
    const uv = geometry.attributes.uv;
    for (let i = 0; i < uv.count; i++) uv.setY(i, uv.getY(i) * length * 0.5 * vScale);
  }
  const rotation = new T.Quaternion().setFromUnitVectors(new T.Vector3(0, 1, 0), direction.normalize());
  const matrix = new T.Matrix4().compose(start.lerp(end, 0.5), rotation, new T.Vector3(1, 1, 1));
  return finish(geometry).applyMatrix4(matrix);
}

async function glbBase64(exporter, mesh) {
  const raw = await exporter.parseAsync(mesh, { binary: true });
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(String(reader.result).split(',')[1]);
    reader.onerror = () => reject(reader.error);
    reader.readAsDataURL(new Blob([raw]));
  });
}

export async function exportMeshes(builders, roughness, { palette = undefined, stats = undefined } = {}) {
  const exporter = new GLTFExporter();
  const meshes = {};
  for (const [name, build] of Object.entries(builders)) {
    const { parts, materials, colors } = build();
    const grouped = parts.length > 1;
    const geometry = grouped ? mergeGeometries(parts, true) : parts[0];
    const slots = materials.map((slot, i) => new T.MeshStandardMaterial({
      name: slot, color: palette ? palette[slot] : colors[i], roughness, metalness: 0,
    }));
    const mesh = new T.Mesh(geometry, grouped ? slots : slots[0]);
    mesh.name = name;
    if (stats) {
      geometry.computeBoundingBox();
      const size = geometry.boundingBox.getSize(new T.Vector3());
      stats[name] = {
        tris: Math.round(geometry.attributes.position.count / 3),
        slots: materials,
        sizeM: size.toArray().map(value => +value.toFixed(2)),
      };
    }
    meshes[name] = await glbBase64(exporter, mesh);
  }
  return meshes;
}
