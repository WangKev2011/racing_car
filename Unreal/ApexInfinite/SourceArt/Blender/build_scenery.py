"""Run with blender -b -P build_scenery.py to rebuild the editable scenery library."""
from pathlib import Path
from math import atan2, sin, cos, pi
import bpy
import bmesh
import sys
from mathutils import Vector, Matrix, noise

# Blender's -P mode does not put the script directory on sys.path.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from apex_blender import export_glb, mesh, save_library, tube, welded_mesh

ROOT = Path(__file__).resolve().parents[1]
EXPORT = ROOT.parent / "Intermediate" / "BlenderScenery"
EXPORT.mkdir(exist_ok=True, parents=True)


if "--export-edits" in sys.argv:
    for prop in bpy.context.scene.objects:
        if prop.type=="MESH" and prop.name.startswith("SM_"):
            export_glb(prop, EXPORT, at_origin=True)
    sys.exit(0)

bpy.ops.wm.read_factory_settings(use_empty=True)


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
    for i in range(5):
        a=i*2.4
        x,y,h=.15*cos(a),.15*sin(a),.36+.05*i
        tube(v,f,[((x*.5,y*.5,0),.009),((x*.8,y*.8,h*.7),.007),((x,y,h),.004)],0,6)
        slots.extend([0]*(len(f)-len(slots)))
        # Two small leaves per stem for a fuller clump silhouette.
        for k in range(2):
            la=a+k*pi+0.5
            lx,ly=x*.55,y*.55
            off=len(v)
            for r,w,z in [(0,.004,h*.42),(.045,.028,h*.5),(.085,.02,h*.58),(.105,.003,h*.6)]:
                for s in [-1,1]:
                    v.append((lx+r*cos(la)-s*w*sin(la),ly+r*sin(la)+s*w*cos(la),z+.01*abs(s)))
            for kk in range(3):
                p=off+kk*2
                f.append((p,p+2,p+3,p+1))
                slots.append(0)
        for j in range(11):
            angle=a+j*2*pi/11
            offset=len(v)
            for r,w,z in [(0,.008,0),(.046,.025,.013),(.09,.024,.028),(.104,.006,.037)]:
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


def rail_post(name):
    """Galvanised steel I-section W-beam post (0.10 x 0.16 x 1.0 m) with bolts."""
    v,f=[],[]
    def box(x0,x1,y0,y1,z0,z1):
        o=len(v)
        v.extend([(x,y,z) for z in (z0,z1) for y in (y0,y1) for x in (x0,x1)])
        for face in [(0,2,3,1),(4,5,7,6),(0,1,5,4),(2,6,7,3),(0,4,6,2),(1,3,7,5)]:
            f.append(tuple(o+i for i in face))
    box(-.05,.05,-.08,-.068,0,1.0)
    box(-.009,.009,-.068,.068,0,1.0)
    box(-.05,.05,.068,.08,0,1.0)
    box(-.021,.021,-.096,-.08,.575,.665)
    box(-.021,.021,.08,.096,.575,.665)
    obj=mesh(name,v,f,["metal"])
    for poly in obj.data.polygons:
        poly.use_smooth=False
    return obj


def refine(path):
    bpy.ops.import_scene.gltf(filepath=str(path))
    obj=next(o for o in bpy.context.selected_objects if o.type=="MESH")
    obj.data.transform(obj.matrix_world)
    obj.parent=None
    obj.matrix_world=Matrix.Identity(4)
    with welded_mesh(obj.data, 0.00001) as bm:
        name=path.stem
        if not name.startswith("SM_Foliage"):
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
       "SM_ApexPetal","SM_RoadsideBeam","SM_RailPost"]
for i,name in enumerate(names):
    if name=="SM_ApexCactus":
        obj=cactus(name)
    elif name=="SM_ApexFlower":
        obj=flower(name)
    elif name=="SM_RoadsideBeam":
        obj=roadside_beam()
    elif name=="SM_RailPost":
        obj=rail_post(name)
    else:
        obj=refine(next(ROOT.rglob(name+".glb")))
    obj.name=name
    export_glb(obj, EXPORT, at_origin=True)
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

save_library(Path(__file__).with_name("Roadside.blend"))
