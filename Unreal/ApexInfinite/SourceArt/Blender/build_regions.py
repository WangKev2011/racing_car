"""Prepare the regional road textures and local roadside meshes from the supplied Poly Haven packs.
Run with Blender in background with --factory-startup --disable-autoexec.
"""
from pathlib import Path
import bpy
import numpy as np
import OpenImageIO as oiio

project = Path(__file__).resolve().parents[2]
packs = project / 'SourceArt/External/FourRegions'
build = project / 'Intermediate/Regions'
build.mkdir(parents=True, exist_ok=True)


def read_tex(folder, pattern, size):
    file = next(folder.rglob('*_' + pattern + '_4k.*'))
    src = oiio.ImageBuf(str(file))
    resized = oiio.ImageBufAlgo.resize(src, roi=oiio.ROI(0, size, 0, size, 0, 1, 0, src.nchannels))
    if resized.has_error:
        raise RuntimeError(resized.geterror())
    return resized.get_pixels(oiio.FLOAT)


def save(name, pixels):
    array = np.ascontiguousarray(np.clip(pixels*255+.5, 0, 255), dtype=np.uint8)
    dst = oiio.ImageOutput.create(str(build / (name+'.png')))
    h,w,c = array.shape
    dst.open(str(build/(name+'.png')), oiio.ImageSpec(w,h,c,oiio.UINT8))
    if not dst.write_image(array):
        raise RuntimeError(dst.geterror())
    dst.close()


for pack, name in [('muddy_tracks','Mud'), ('snow_05','Snow')]:
    folder = packs/pack
    save('T_'+name, read_tex(folder,'diff',2048)[:,:,:3])
    # Pack DirectX tangent-space XY and roughness. Reconstruct Z in the road shader.
    normal = read_tex(folder,'nor_gl',1024)[:,:,:3].copy()
    normal[:,:,1] = 1.-normal[:,:,1]
    normal[:,:,2] = read_tex(folder,'rough',1024)[:,:,0]
    save('T_'+name+'_Data', normal)


def build_prop(pack, key, obj, cols, maxtris, size=1024):
    folder = packs / pack
    bpy.ops.wm.open_mainfile(filepath=str(next(folder.glob('*4k.blend'))), load_ui=False, use_scripts=False)
    bpy.ops.object.select_all(action='DESELECT')
    source = bpy.data.objects[obj]
    mesh = source.data.copy()
    mesh.transform(source.matrix_world)
    coords = np.empty((len(mesh.vertices),3),np.float32)
    mesh.vertices.foreach_get('co',coords.ravel())
    lo,hi = coords.min(axis=0),coords.max(axis=0)
    center = (lo+hi)*.5
    coords -= (center[0],center[1],lo[2])
    coords /= float((hi-lo)[2])  # unit height
    mesh.vertices.foreach_set('co',coords.ravel())
    mesh.materials.clear()
    mesh.update()
    scene = bpy.data.scenes.new('Export')
    bpy.context.window.scene = scene
    stem = 'SM_Region_'+key
    m = bpy.data.objects.new(stem, mesh)
    scene.collection.objects.link(m)
    bpy.context.view_layer.objects.active = m
    m.select_set(True)
    mesh.calc_loop_triangles()
    n = len(mesh.loop_triangles)
    if n > maxtris:
        dec = m.modifiers.new('Distance budget','DECIMATE')
        dec.ratio = maxtris/n
        bpy.ops.object.modifier_apply(modifier=dec.name)
    mesh = m.data
    mesh.name = stem
    tex = read_tex(folder,'diff',size)[:,:,:3]
    if cols:
        alpha = read_tex(folder,'alpha',size)[:,:,0:1]
        tex = np.concatenate([tex,alpha],axis=2)
    save('T_'+key,tex)
    bpy.ops.export_scene.gltf(filepath=str(build/(stem+'.glb')), export_format='GLB',use_selection=True,use_active_scene=True,
        export_materials='NONE',export_texcoords=True,export_normals=True,export_animations=False)
    print('REGION MESH',stem, list(m.dimensions),len(mesh.polygons),flush=True)


build_prop('calathea_orbifolia_01','Calathea','calathea_orbifolia_01_b',True,2400)
build_prop('anthurium_botany_01','Anthurium','anthurium_botany_01_a',True,1200)
build_prop('root_cluster_01','Roots','root_cluster_01',False,4500)
build_prop('namaqualand_rocks_01','Outcrop','namaqualand_rocks_01_a_LOD3',False,3000)
build_prop('mountainside','RockFace','mountainside_LOD3',False,7000,2048)
