"""Reusable material graph operations for the Unreal art builders."""
import unreal

lib = unreal.MaterialEditingLibrary


def fresh_material(name, folder, *, replace=False):
    editor = unreal.EditorAssetLibrary
    path = folder + "/" + name
    if editor.does_asset_exist(path):
        if replace:
            editor.delete_asset(path)
        else:
            asset = unreal.load_asset(path)
            if not isinstance(asset, unreal.Material):
                raise RuntimeError("Unexpected existing asset: " + path)
            lib.delete_all_material_expressions(asset)
            return asset
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    if not asset:
        raise RuntimeError("create_asset failed: " + path)
    return asset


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
