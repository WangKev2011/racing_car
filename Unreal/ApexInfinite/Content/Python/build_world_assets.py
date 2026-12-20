"""Builds the streamed-world textures, materials and prop meshes under /Game/World.

Run from the project root:
  UnrealEditor-Cmd.exe Unreal/ApexInfinite/ApexInfinite.uproject -run=pythonscript ^
    -script=Unreal/ApexInfinite/Content/Python/build_world_assets.py -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout

The material graphs are saved without a precompiled shader map; the editor/game
compiles them on first load.
"""
import os
from pathlib import Path
import unreal

source = Path(unreal.Paths.project_dir()) / "SourceArt" / "World"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("APEX_WORLD " + str(msg))


def fresh_asset(name, folder, cls, factory):
    path = folder + "/" + name
    if editor.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.Material):
            lib.delete_all_material_expressions(asset)
            return asset
        raise RuntimeError("Unexpected existing asset: " + path)
    asset = tools.create_asset(name, folder, cls, factory)
    if not asset:
        raise RuntimeError("create_asset failed: " + path)
    return asset


def import_textures():
    folder = "/Game/World/Textures"
    tasks = []
    for filename in ("T_Asphalt.jpg", "T_TerrainDetail.png", "T_FoliageDetail.png"):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str((source / filename).resolve()))
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    textures = {}
    for name in ("T_Asphalt", "T_TerrainDetail", "T_FoliageDetail"):
        tex = unreal.load_asset(folder + "/" + name)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError("Texture import failed: " + name)
        try:
            tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
            tex.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP)
            editor.save_loaded_asset(tex)
        except Exception as exc:
            log("texture wrap property skipped for %s: %s" % (name, exc))
        textures[name] = tex
        log("texture %s %dx%d" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    return textures


def wire(src, src_out, dst, dst_in):
    if not lib.connect_material_expressions(src, src_out, dst, dst_in):
        raise RuntimeError("connect failed: %s.%s -> %s.%s" % (src.get_name(), src_out, dst.get_name(), dst_in))


def wire_any(src, outs, dst, dst_in):
    for out in outs:
        if lib.connect_material_expressions(src, out, dst, dst_in):
            return out
    raise RuntimeError("connect failed for any output of %s -> %s.%s" % (src.get_name(), dst.get_name(), dst_in))


def tex_sample(mat, x, y, texture):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    node.texture = texture
    node.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    return node


def mul(mat, x, y, a, a_out, b, b_out):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    wire_any(a, a_out, node, "A")
    wire_any(b, b_out, node, "B")
    return node


def const(mat, x, y, value):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    node.r = float(value)
    return node


def make_terrain(textures):
    mat = fresh_asset("M_ApexTerrain", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    detail = tex_sample(mat, -900, -120, textures["T_TerrainDetail"])
    vcol = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 140)
    a = mul(mat, -650, -40, detail, ("RGB",), vcol, ("RGB",))
    boost = const(mat, -650, 170, 1.85)
    b = mul(mat, -420, 0, a, ("",), boost, ("",))
    # A second spatial scale breaks up repeating grass and gives exposed slopes a stony grain.
    sample = tex_sample(mat, -630, 470, textures["T_RockyTerrain"])
    coord = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -930, 460)
    coord.set_editor_property("u_tiling", .27)
    coord.set_editor_property("v_tiling", .27)
    wire(coord, "", sample, "Coordinates")
    grain = lib.create_material_expression(mat, unreal.MaterialExpressionDesaturation, -380, 440)
    wire(sample, "RGB", grain, "")
    scale = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, 380)
    scale.set_editor_property("const_b", 1.4)
    wire(grain, "", scale, "A")
    bias = lib.create_material_expression(mat, unreal.MaterialExpressionAdd, 0, 380)
    bias.set_editor_property("const_b", .67)
    wire(scale, "", bias, "A")
    soil = mul(mat, 180, 120, b, ("",), bias, ("",))
    lib.connect_material_property(soil, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = const(mat, -420, 210, 0.9)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const(mat, -420, 310, 0.22)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mat.set_editor_property("two_sided", False)
    return mat


def make_asphalt(textures):
    mat = fresh_asset("M_ApexAsphalt", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    detail = tex_sample(mat, -800, -80, textures["T_Asphalt"])
    vcol = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -800, 180)
    a = mul(mat, -560, -40, detail, ("RGB",), vcol, ("RGB",))
    boost = const(mat, -560, 200, .48)
    b = mul(mat, -340, 0, a, ("",), boost, ("",))
    lib.connect_material_property(b, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = const(mat, -340, 220, 0.78)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const(mat, -340, 320, 0.36)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    return mat


def make_road_detail():
    mat = fresh_asset("M_ApexRoadDetail", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    vcol = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -700, -40)
    lib.connect_material_property(vcol, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = const(mat, -700, 200, 0.86)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const(mat, -700, 300, 0.18)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    return mat


def make_paint():
    mat = fresh_asset("M_ApexPaint", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    vcol = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -700, -40)
    lib.connect_material_property(vcol, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    em = const(mat, -700, 200, 0.045)
    mulnode = mul(mat, -430, 60, vcol, ("RGB",), em, ("",))
    lib.connect_material_property(mulnode, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    rough = const(mat, -430, 240, 0.46)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    return mat


def make_prop_custom(textures):
    mat = fresh_asset("M_ApexProp", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    detail = tex_sample(mat, -980, -140, textures["T_FoliageDetail"])
    inst = lib.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData3Vector, -980, 120)
    inst.set_editor_property("data_index", 0)
    inst.set_editor_property("const_default_value", unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    a = mul(mat, -720, -60, detail, ("RGB",), inst, ("",))
    boost = const(mat, -720, 200, 1.85)
    b = mul(mat, -480, 0, a, ("",), boost, ("",))
    lib.connect_material_property(b, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = const(mat, -480, 250, 0.86)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const(mat, -480, 350, 0.22)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mat.set_editor_property("two_sided", True)
    return mat


def make_prop_fixed(textures):
    mat = fresh_asset("M_ApexPropFixed", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    detail = tex_sample(mat, -980, -140, textures["T_FoliageDetail"])
    tint = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -980, 120)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    a = mul(mat, -720, -60, detail, ("RGB",), tint, ("RGB", "", "RGBA"))
    boost = const(mat, -720, 200, 1.75)
    b = mul(mat, -480, 0, a, ("",), boost, ("",))
    lib.connect_material_property(b, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = const(mat, -480, 250, 0.84)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const(mat, -480, 350, 0.24)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mat.set_editor_property("two_sided", True)
    return mat


def make_water():
    mat = fresh_asset("M_ApexWater", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    base = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -700, -80)
    base.set_editor_property("parameter_name", "WaterColor")
    base.set_editor_property("default_value", unreal.LinearColor(0.025, 0.16, 0.19, 1.0))
    lib.connect_material_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = const(mat, -700, 180, 0.31)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = const(mat, -700, 280, 0.0)
    lib.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    spec = const(mat, -700, 380, 0.29)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    opacity = const(mat, -700, 480, 0.78)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    # Use world-space ripples so adjacent streamed strips share the same crests.
    pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -700, 660)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 850)
    custom = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -360, 700)
    pins = []
    for name in ("P", "T"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    custom.set_editor_property("inputs", pins)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("code", """
float2 q = P.xy * .009;
float warp = sin(.19*q.y + .12*q.x + .17*T) + .5*cos(.26*q.x - .12*T);
float2 slope = float2(.014*sin(q.x + .52*q.y + warp + T) + .008*cos(1.3*q.y - .72*T),
                      .012*cos(q.y - .47*q.x + warp - .82*T));
return normalize(float3(slope, 1));
""")
    wire(pos, "", custom, "P")
    wire(time, "", custom, "T")
    lib.connect_material_property(custom, "", unreal.MaterialProperty.MP_NORMAL)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    return mat


def import_meshes():
    folder = "/Game/World/Meshes"
    expected = ["SM_ApexBroadleaf", "SM_ApexConifer", "SM_ApexBush", "SM_ApexCactus",
                "SM_ApexRock", "SM_ApexGrass", "SM_ApexFlower"]
    for name in expected:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str((source / (name + ".glb")).resolve()))
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])
        assets = editor.list_assets(folder, recursive=True)
        matches = []
        for p in assets:
            data = editor.find_asset_data(p)
            if data.asset_class_path.asset_name != "StaticMesh":
                continue
            base = p.split("/")[-1].split(".")[0]
            if base == name or base.startswith(name):
                matches.append(p)
        if not matches:
            raise RuntimeError("Mesh import failed: " + name)
        path = matches[0]
        target = folder + "/" + name
        if path.split(".")[0] != target:
            if not editor.rename_asset(path, target):
                raise RuntimeError("Mesh rename failed: " + path)
        mesh = unreal.load_asset(target)
        slots = []
        try:
            for sm in mesh.static_materials:
                try:
                    slots.append(str(sm.material_slot_name))
                except Exception:
                    slots.append(str(sm.imported_material_slot_name))
        except Exception as exc:
            slots.append("slot-log-failed:%s" % exc)
        log("mesh %s slots=%s bounds=%s" % (target, slots, mesh.get_bounding_box()))
    editor.save_directory("/Game/World/Meshes", only_if_is_dirty=True)


materials_only = bool(os.environ.get("APEX_WORLD_MATERIALS_ONLY"))
textures = ({n:unreal.load_asset("/Game/World/Textures/"+n) for n in ("T_Asphalt","T_TerrainDetail","T_FoliageDetail")}
            if materials_only else import_textures())
rock_path="/Game/World/Textures/T_RockyTerrain"
if not editor.does_asset_exist(rock_path):
    task=unreal.AssetImportTask()
    task.filename=str((source/"T_RockyTerrain.jpg").resolve())
    task.destination_path="/Game/World/Textures"
    task.automated=task.save=True
    tools.import_asset_tasks([task])
textures["T_RockyTerrain"]=unreal.load_asset(rock_path)
make_terrain(textures)
make_asphalt(textures)
make_paint()
make_road_detail()
make_prop_custom(textures)
make_prop_fixed(textures)
make_water()
editor.save_directory("/Game/World/Materials", only_if_is_dirty=True)
if not materials_only:
    import_meshes()
editor.save_directory("/Game/World", only_if_is_dirty=True)
log("DONE")
