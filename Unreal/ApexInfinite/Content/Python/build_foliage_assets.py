"""Builds botanical foliage textures, masked two-sided ISM materials and meshes
under /Game/World/Foliage.

Run from the repository root:
  "C:\\Users\\Administrator\\Epic Games\\UE_5.9\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" ^
    "Unreal/ApexInfinite/ApexInfinite.uproject" -run=pythonscript ^
    -script="Unreal/ApexInfinite/Content/Python/build_foliage_assets.py" ^
    -unattended -nullrhi -nosound -NoSplash -NoP4 -stdout
"""
from pathlib import Path
import os
import unreal

ROOT = "/Game/World/Foliage"
TEX_DIR = ROOT + "/Textures"
MAT_DIR = ROOT + "/Materials"
MESH_DIR = ROOT + "/Meshes"

source = Path(unreal.Paths.project_dir()) / "SourceArt" / "Foliage"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
editor = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("APEX_FOLIAGE " + str(msg))


def fresh_asset(name, folder, cls, factory):
    path = folder + "/" + name
    if editor.does_asset_exist(path):
        asset=unreal.load_asset(path)
        lib.delete_all_material_expressions(asset)
        return asset
    asset = tools.create_asset(name, folder, cls, factory)
    if not asset:
        raise RuntimeError("create_asset failed: " + path)
    return asset


def wire_any(src, outs, dst, dst_in):
    for out in outs:
        if lib.connect_material_expressions(src, out, dst, dst_in):
            return out
    raise RuntimeError("connect failed for %s -> %s.%s" % (src.get_name(), dst.get_name(), dst_in))


def const1(mat, x, y, value):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    node.r = float(value)
    return node


def const3(mat, x, y, r, g, b):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.constant = unreal.LinearColor(float(r), float(g), float(b), 1.0)
    return node


def mul(mat, x, y, a, a_out, b, b_out):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    wire_any(a, a_out, node, "A")
    wire_any(b, b_out, node, "B")
    return node


def import_textures():
    specs = [
        ("T_BroadleafBranch", "T_BroadleafBranch.png", True),
        ("T_ConiferBough", "T_ConiferBough.png", True),
        ("T_GrassClump", "T_GrassClump.png", True),
        ("T_TreeBark", "T_TreeBark.png", False),
    ]
    tasks = []
    for _name, filename, _is_card in specs:
        fp = (source / filename).resolve()
        if not fp.exists():
            raise RuntimeError("Missing source texture: " + str(fp))
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(fp))
        task.set_editor_property("destination_path", TEX_DIR)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    tools.import_asset_tasks(tasks)

    textures = {}
    for name, _filename, is_card in specs:
        tex = unreal.load_asset(TEX_DIR + "/" + name)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError("Texture import failed: " + name)
        addr = unreal.TextureAddress.TA_CLAMP if is_card else unreal.TextureAddress.TA_WRAP
        tex.set_editor_property("address_x", addr)
        tex.set_editor_property("address_y", addr)
        if is_card:
            try:
                # Preserve alpha coverage across mip levels so distant silhouettes stay full.
                tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.34))
            except Exception as exc:
                log("alpha_coverage_thresholds skipped for %s: %s" % (name, exc))
        editor.save_loaded_asset(tex)
        textures[name] = tex
        log("texture %s %dx%d card=%s" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), is_card))
    return textures


def make_foliage_material(name, texture, default_rgb, boost, roughness, subsurface_scale):
    mat = fresh_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.34)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    sample = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -1100, -180)
    sample.texture = texture
    sample.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    # The untextured glTF cards carry bottom-origin UVs; the authored PNG starts at its top.
    uv=lib.create_material_expression(mat,unreal.MaterialExpressionTextureCoordinate,-1540,-180)
    uv.set_editor_property("v_tiling",-1.)
    offset=lib.create_material_expression(mat,unreal.MaterialExpressionConstant2Vector,-1540,-10)
    offset.set_editor_property("g",1.)
    add=lib.create_material_expression(mat,unreal.MaterialExpressionAdd,-1300,-160)
    wire_any(uv,("",),add,"A")
    wire_any(offset,("",),add,"B")
    wire_any(add,("",),sample,"Coordinates")

    # PerInstanceCustomData RGB (indices 0,1,2) with default fallback both when
    # custom data is absent and when uninitialized (0,0,0).
    inst = lib.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData3Vector, -1100, 140)
    inst.set_editor_property("data_index", 0)
    inst.set_editor_property(
        "const_default_value",
        unreal.LinearColor(default_rgb[0], default_rgb[1], default_rgb[2], 1.0),
    )

    ones = const3(mat, -1100, 320, 1.0, 1.0, 1.0)
    sum_rgb = lib.create_material_expression(mat, unreal.MaterialExpressionDotProduct, -880, 260)
    wire_any(inst, ("",), sum_rgb, "A")
    wire_any(ones, ("",), sum_rgb, "B")

    thresh = const1(mat, -880, 380, 0.001)
    fallback = const3(mat, -880, 480, default_rgb[0], default_rgb[1], default_rgb[2])

    choose = lib.create_material_expression(mat, unreal.MaterialExpressionIf, -660, 180)
    wire_any(sum_rgb, ("",), choose, "A")
    wire_any(thresh, ("",), choose, "B")
    wire_any(inst, ("",), choose, "AGreaterThanB")
    wire_any(fallback, ("",), choose, "AEqualsB")
    wire_any(fallback, ("",), choose, "ALessThanB")

    tinted = mul(mat, -440, -40, sample, ("RGB",), choose, ("",))
    boost_c = const1(mat, -440, 140, boost)
    base_col = mul(mat, -240, -20, tinted, ("",), boost_c, ("",))
    lib.connect_material_property(base_col, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Backlit foliage subsurface tint
    sub_c = const1(mat, -240, 160, subsurface_scale)
    sub_col = mul(mat, -60, 140, base_col, ("",), sub_c, ("",))
    lib.connect_material_property(sub_col, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)

    # Masked silhouette from texture alpha
    lib.connect_material_property(sample, "A", unreal.MaterialProperty.MP_OPACITY_MASK)

    rough = const1(mat, -240, 280, roughness)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const1(mat, -240, 380, 0.24)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    editor.save_loaded_asset(mat)
    log(
        "material %s blend=%s shading=%s two_sided=%s ism=%s"
        % (
            name,
            mat.get_editor_property("blend_mode"),
            mat.get_editor_property("shading_model"),
            mat.get_editor_property("two_sided"),
            mat.get_editor_property("used_with_instanced_static_meshes"),
        )
    )
    return mat


def make_bark_material(texture):
    mat = fresh_asset("M_FoliageBark", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    sample = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -760, -80)
    sample.texture = texture
    sample.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR

    tint = const3(mat, -760, 140, 0.92, 0.86, 0.78)
    base = mul(mat, -480, 0, sample, ("RGB",), tint, ("",))
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)

    rough = const1(mat, -480, 200, 0.88)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = const1(mat, -480, 300, 0.16)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    editor.save_loaded_asset(mat)
    log("material M_FoliageBark ism=%s" % mat.get_editor_property("used_with_instanced_static_meshes"))
    return mat


def import_meshes(materials):
    mesh_specs = [
        ("SM_FoliageBroadleaf", {"bark": materials["bark"], "foliage": materials["broadleaf"]}),
        ("SM_FoliageConifer", {"bark": materials["bark"], "foliage": materials["conifer"]}),
        ("SM_FoliageGrass", {"foliage": materials["grass"]}),
        ("SM_FoliageBush", {"bark": materials["bark"], "foliage": materials["broadleaf"]}),
    ]

    for name, slot_map in mesh_specs:
        glb_path = (source / (name + ".glb")).resolve()
        if not glb_path.exists():
            raise RuntimeError("Missing source mesh: " + str(glb_path))

        sub_folder = MESH_DIR + "/_tmp_" + name
        if editor.does_directory_exist(sub_folder):
            editor.delete_directory(sub_folder)

        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(glb_path))
        task.set_editor_property("destination_path", sub_folder)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])

        assets = editor.list_assets(sub_folder, recursive=True)
        meshes = [
            p
            for p in assets
            if editor.find_asset_data(p).asset_class_path.asset_name == "StaticMesh"
        ]
        if not meshes:
            raise RuntimeError("StaticMesh import failed for " + name)

        target = MESH_DIR + "/" + name
        if editor.does_asset_exist(target):
            editor.delete_asset(target)
        if not editor.rename_asset(meshes[0], target):
            raise RuntimeError("Failed to move mesh to " + target)

        mesh = unreal.load_asset(target)
        static_mats = list(mesh.get_editor_property("static_materials"))
        assigned = []
        for idx, sm in enumerate(static_mats):
            slot_name = str(sm.material_slot_name).lower()
            mat_to_set = None
            if "bark" in slot_name and "bark" in slot_map:
                mat_to_set = slot_map["bark"]
            elif "foliage" in slot_name and "foliage" in slot_map:
                mat_to_set = slot_map["foliage"]
            elif len(slot_map) == 1:
                mat_to_set = next(iter(slot_map.values()))
            elif idx == 0 and "bark" in slot_map:
                mat_to_set = slot_map["bark"]
            elif "foliage" in slot_map:
                mat_to_set = slot_map["foliage"]

            if mat_to_set:
                mesh.set_material(idx, mat_to_set)
                assigned.append("%d:%s->%s" % (idx, sm.material_slot_name, mat_to_set.get_path_name()))
            else:
                assigned.append("%d:%s->UNASSIGNED" % (idx, sm.material_slot_name))

        editor.save_loaded_asset(mesh)

        # Clean up temporary GLB placeholder materials imported into _tmp_*
        if editor.does_directory_exist(sub_folder):
            editor.delete_directory(sub_folder)

        bb = mesh.get_bounding_box()
        ext = bb.max - bb.min
        log(
            "mesh %s bounds_cm=(%.1f, %.1f, %.1f) minZ=%.1f slots=[%s]"
            % (mesh.get_path_name(), ext.x, ext.y, ext.z, bb.min.z, ", ".join(assigned))
        )


textures = import_textures()
materials = {
    "broadleaf": make_foliage_material("M_FoliageBroadleaf", textures["T_BroadleafBranch"], (0.24, 0.44, 0.14), 1.30, 0.62, 0.44),
    "conifer": make_foliage_material("M_FoliageConifer", textures["T_ConiferBough"], (0.11, 0.30, 0.17), 1.35, 0.68, 0.36),
    "grass": make_foliage_material("M_FoliageGrass", textures["T_GrassClump"], (0.28, 0.48, 0.16), 1.38, 0.56, 0.48),
    "bark": make_bark_material(textures["T_TreeBark"]),
}
if not os.environ.get("APEX_FOLIAGE_MATERIALS_ONLY"):
    import_meshes(materials)
editor.save_directory(ROOT, only_if_is_dirty=True)
log("DONE")
