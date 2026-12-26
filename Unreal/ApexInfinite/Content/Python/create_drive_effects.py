import unreal

lib = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
path = "/Game/Cars/Effects/M_TireMist"
material = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else tools.create_asset("M_TireMist", "/Game/Cars/Effects", unreal.Material, unreal.MaterialFactoryNew())
lib.delete_all_material_expressions(material)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)
def node(cls):
    return lib.create_material_expression(material, cls, 0, 0)
def wire(src, label, dst, pin):
    assert lib.connect_material_expressions(src, label, dst, pin)
uv = node(unreal.MaterialExpressionTextureCoordinate)
mid = node(unreal.MaterialExpressionConstant2Vector)
mid.set_editor_property("r", .5)
mid.set_editor_property("g", .5)
distance = node(unreal.MaterialExpressionDistance)
wire(uv, "", distance, "A")
wire(mid, "", distance, "B")
diameter = node(unreal.MaterialExpressionMultiply)
diameter.set_editor_property("const_b", 2.)
wire(distance, "", diameter, "A")
invert = node(unreal.MaterialExpressionOneMinus)
wire(diameter, "", invert, "")
clamp = node(unreal.MaterialExpressionSaturate)
wire(invert, "", clamp, "")
fade = node(unreal.MaterialExpressionMultiply)
wire(clamp, "", fade, "A")
wire(clamp, "", fade, "B")
color = node(unreal.MaterialExpressionVertexColor)
alpha = node(unreal.MaterialExpressionMultiply)
wire(color, "A", alpha, "A")
wire(fade, "", alpha, "B")
lib.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
lib.recompile_material(material)
unreal.EditorAssetLibrary.save_loaded_asset(material)
# Record the Interchange PBR parameters shared by the replacement vehicle bodies.
body = unreal.load_asset("/Game/Cars/Rig/divo/Body")
for slot in body.static_materials:
    if any(n in str(slot.material_slot_name) for n in ("body", "Lamp")):
        mat = slot.material_interface
        unreal.log_warning("APEX_SLOT " + str(slot.material_slot_name) + " " + str(lib.get_vector_parameter_names(mat)) + " " + str(lib.get_scalar_parameter_names(mat)))
