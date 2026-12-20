"""Run with blender -b -P build_scenery.py to rebuild the editable scenery library."""
from pathlib import Path
from math import atan2, sin, cos, pi
import bpy
import bmesh
import sys
from mathutils import Vector, Matrix, noise

ROOT = Path(__file__).resolve().parents[1]
EXPORT = ROOT.parent / "Intermediate" / "BlenderScenery"
EXPORT.mkdir(exist_ok=True, parents=True)


def export_prop(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    location=obj.location.copy()
    try:
        obj.location=(0,0,0)
        bpy.context.view_layer.update()
        bpy.ops.export_scene.gltf(filepath=str(EXPORT/(obj.name+".glb")),use_selection=True,
                                  export_format="GLB",export_image_format="NONE",export_yup=True)
    finally:
        obj.location=location


if "--export-edits" in sys.argv:
    for prop in bpy.context.scene.objects:
        if prop.type=="MESH" and prop.name.startswith("SM_"):
            export_prop(prop)
    sys.exit(0)

bpy.ops.wm.read_factory_settings(use_empty=True)
library = bpy.context.scene.collection


def mesh(name, vertices, faces, materials, slots=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    library.objects.link(obj)
    for mat in materials:
        data.materials.append(bpy.data.materials.get(mat) or bpy.data.materials.new(mat))
    for index, poly in enumerate(data.polygons):
        poly.use_smooth = True
        poly.material_index = slots[index] if slots else 0
    return obj


def tube(vertices, faces, stations, ribs, segments):
    # Sweep a fluted cross section around a curved centreline, including its two caps.
    base = len(vertices)
    for j, (center, radius) in enumerate(stations):
        axis = (Vector(stations[min(j+1,len(stations)-1)][0]) -
                Vector(stations[max(j-1,0)][0])).normalized()
        tangent = Vector((0,1,0)).cross(axis).normalized()
        normal = axis.cross(tangent)
        for i in range(segments):
            a = 2*pi*i/segments
            r = radius * (1+.09*cos(ribs*a))
            vertices.append(Vector(center) + r*(cos(a)*tangent+sin(a)*normal))
            if j:
                idx = base+j*segments+i
                nxt = base+j*segments+(i+1)%segments
                faces.append((idx-segments,nxt-segments,nxt,idx))
    faces.append(tuple(base+i for i in reversed(range(segments))))
    faces.append(tuple(len(vertices)-segments+i for i in range(segments)))


def cactus(name):
    v,f=[],[]
    tube(v,f,[((0,0,z),r) for z,r in [(0,.29),(.22,.33),(1.6,.28),(2.95,.25),(3.13,.2),(3.26,.11),(3.29,.025)]],12,48)
    for side,h in [(-1,1.06),(1,1.5)]:
        stations=[((side*x,side*y,h+z),r) for x,y,z,r in
                  [(.17,0,0,.15),(.42,.02,.03,.17),(.62,.05,.14,.16),
                   (.72,.07,.34,.15),(.74,.10,.68,.14),(.71,.12,.98,.13),
                   (.70,.12,1.08,.08),(.70,.12,1.12,.015)]]
        tube(v,f,stations,8,32)
    return mesh(name,v,f,["cactus"])


def flower(name):
    v,f,slots=[],[],[]
    for i in range(4):
        a=i*2.4
        x,y,h=.14*cos(a),.14*sin(a),.40+.045*i
        tube(v,f,[((x*.5,y*.5,0),.009),((x*.8,y*.8,h*.7),.007),((x,y,h),.004)],0,6)
        slots.extend([0]*(len(f)-len(slots)))
        for j in range(9):
            angle=a+j*2*pi/9
            offset=len(v)
            for r,w,z in [(0,.008,0),(.042,.022,.012),(.081,.021,.025),(.093,.006,.033)]:
                for s in [-1,0,1]:
                    v.append((x+r*cos(angle)-s*w*sin(angle),y+r*sin(angle)+s*w*cos(angle),h+z+.006*abs(s)))
            for k in range(3):
                for n in range(2):
                    p=offset+k*3+n
                    f.append((p,p+3,p+4,p+1))
                    slots.append(1)
        tube(v,f,[((x,y,h),.02),((x,y,h+.016),.018),((x,y,h+.022),.006)],0,10)
        slots.extend([1]*(len(f)-len(slots)))
    return mesh(name,v,f,["stem","bloom"],slots)


def refine(path):
    bpy.ops.import_scene.gltf(filepath=str(path))
    obj=next(o for o in bpy.context.selected_objects if o.type=="MESH")
    obj.data.transform(obj.matrix_world)
    obj.parent=None
    obj.matrix_world=Matrix.Identity(4)
    bm=bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001)
    name=path.stem
    if name.startswith("SM_Foliage"):
        # A twisted inner layer fills the gaps between branch cards. UVs are copied
        # with the faces so all distances still use the seasonal botanical atlases.
        cards=[f for f in bm.faces if "foliage" in obj.data.materials[f.material_index].name.lower()]
        if not cards:
            raise ValueError("Missing foliage material on "+name)
        geo=bmesh.ops.duplicate(bm,geom=cards)["geom"]
        verts=[e for e in geo if isinstance(e,bmesh.types.BMVert)]
        for vert in verts:
            x,y,z=vert.co
            a=.89+.075*z
            vert.co=(.83*(x*cos(a)-y*sin(a)),.83*(x*sin(a)+y*cos(a)),z*.87)
    else:
        bmesh.ops.subdivide_edges(bm,edges=list(bm.edges),cuts=2,use_grid_fill=True)
        for vert in bm.verts:
            x,y,z=vert.co
            if name.endswith("Rock"):
                n=noise.noise_vector(Vector((x*3.8,y*3.8,z*3.8)))
                vert.co+=Vector((.074*n.x,.074*n.y,.049*n.z*min(1,abs(z)*3)))
            elif name.endswith("Balloon") and z>-1.62:
                rib=1.+.031*cos(16*atan2(y,x))
                vert.co.x*=rib
                vert.co.y*=rib
            elif name.endswith(("Petal","Leaf")):
                vert.co.z+=.15*abs(x)+.07*y*sin(24*x)
        for face in bm.faces:
            face.smooth=not name.endswith("Rock")
    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    return obj


def roadside_beam():
    bpy.ops.mesh.primitive_cube_add(size=1)
    obj=bpy.context.object
    mod=obj.modifiers.new("Rolled edges","BEVEL")
    mod.width=.045
    mod.segments=3
    bpy.ops.object.modifier_apply(modifier=mod.name)
    obj.data.materials.append(bpy.data.materials.new("metal"))
    return obj


names=["SM_FoliageBroadleaf","SM_FoliageConifer","SM_FoliageBush","SM_FoliageGrass",
       "SM_ApexRock","SM_ApexCactus","SM_ApexFlower","SM_ApexBalloon","SM_ApexLeaf",
       "SM_ApexPetal","SM_RoadsideBeam"]
for i,name in enumerate(names):
    if name=="SM_ApexCactus":
        obj=cactus(name)
    elif name=="SM_ApexFlower":
        obj=flower(name)
    elif name=="SM_RoadsideBeam":
        obj=roadside_beam()
    else:
        obj=refine(next(ROOT.rglob(name+".glb")))
    obj.name=name
    export_prop(obj)
    obj.location=((i%4)*12,(i//4)*12,0)
    obj.asset_mark()

# Keep the editable file self-contained. Runtime materials use the same atlases
# with an extra per-instance seasonal tint assigned by Unreal.
for key,atlas in [("Broadleaf","BroadleafBranch"),("Bush","BroadleafBranch"),
                  ("Conifer","ConiferBough"),("Grass","GrassClump")]:
    for mat in bpy.data.objects["SM_Foliage"+key].data.materials:
        bark=mat.name.startswith("bark")
        image_path=next((ROOT/"Foliage").rglob("T_"+("TreeBark" if bark else atlas)+".png"))
        mat.use_nodes=True
        nodes=mat.node_tree.nodes
        texture=nodes.new("ShaderNodeTexImage")
        texture.image=bpy.data.images.load(str(image_path),check_existing=True)
        texture.image.pack()
        shader=next(n for n in nodes if n.type=="BSDF_PRINCIPLED")
        mat.node_tree.links.new(texture.outputs["Color"],shader.inputs["Base Color"])
        if not bark:
            mat.node_tree.links.new(texture.outputs["Alpha"],shader.inputs["Alpha"])

bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(Path(__file__).with_name("Roadside.blend")),compress=True)
