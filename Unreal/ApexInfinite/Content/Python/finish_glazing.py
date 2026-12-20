"""Assign a two-sided, view-dependent automotive windshield to the articulated bodies."""
import json
import struct
from pathlib import Path
import unreal

lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
path = "/Game/Cars/Effects/M_AutomotiveGlass"
mat = unreal.load_asset(path) if assets.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "M_AutomotiveGlass", "/Game/Cars/Effects", unreal.Material, unreal.MaterialFactoryNew())
lib.delete_all_material_expressions(mat)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
mat.set_editor_property("screen_space_reflections", False)
mat.set_editor_property("two_sided", True)

def expr(kind):
    return lib.create_material_expression(mat, kind)
def wire(a, output, b, pin):
    assert lib.connect_material_expressions(a, output, b, pin), pin

reflect = expr(unreal.MaterialExpressionReflectionVectorWS)
env = expr(unreal.MaterialExpressionTextureSample)
env.texture = unreal.load_asset("/Game/Studio/modern_buildings_2_1k")
env.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
wire(reflect, "", env, "Coordinates")
tint = expr(unreal.MaterialExpressionMultiply)
wire(env, "RGB", tint, "A")
tint.set_editor_property("const_b", .035)
color = expr(unreal.MaterialExpressionAdd)
base = expr(unreal.MaterialExpressionConstant3Vector)
base.set_editor_property("constant", unreal.LinearColor(.035,.072,.105,1.))
wire(tint, "", color, "A")
wire(base, "", color, "B")
lib.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
roughness = expr(unreal.MaterialExpressionConstant)
roughness.set_editor_property("r", .23)
lib.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
dist = expr(unreal.MaterialExpressionDistance)
wire(expr(unreal.MaterialExpressionCameraPositionWS),"",dist,"A")
wire(expr(unreal.MaterialExpressionObjectPositionWS),"",dist,"B")
edge = expr(unreal.MaterialExpressionFresnel)
alpha = expr(unreal.MaterialExpressionCustom)
alpha.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
alpha.set_editor_property("code", "return lerp(0.045 + 0.12 * edge, 0.26 + 0.40 * edge, smoothstep(145.0, 360.0, dist));")
inputs = []
for n in ("dist", "edge"):
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", n)
    inputs.append(pin)
alpha.set_editor_property("inputs", inputs)
wire(dist,"",alpha,"dist")
wire(edge,"",alpha,"edge")
lib.connect_material_property(alpha,"",unreal.MaterialProperty.MP_OPACITY)
assets.save_loaded_asset(mat)
root = Path(unreal.Paths.project_dir()) / "SourceArt" / "Rig"
for car in ("aventador","huayra","veyron"):
    data=(root / (car+"_rig.glb")).read_bytes()
    length,=struct.unpack_from("<I",data,12)
    materials=json.loads(data[20:20+length])["materials"]
    outer=next(m["name"] for m in materials if m.get("alphaMode")=="BLEND" and abs(m["pbrMetallicRoughness"].get("baseColorFactor",[0,0,0,0])[3]-.87)<.001)
    for mesh_path in ("/Game/Cars/Rig/"+car+"/Body", "/Game/Cars/Blender/SM_"+car+"_shell"):
        if not assets.does_asset_exist(mesh_path):
            continue
        mesh=unreal.load_asset(mesh_path)
        index=next(i for i,s in enumerate(mesh.static_materials) if str(s.material_slot_name).lower()==outer.lower())
        if mesh.get_material(index)!=mat:
            mesh.set_material(index,mat)
        settings=mesh.get_editor_property("nanite_settings")
        if settings.enabled:
            settings.enabled=False
            mesh.set_editor_property("nanite_settings",settings)
        assets.save_loaded_asset(mesh)
    unreal.log_warning("APEX_GLASS "+car+" "+outer)

