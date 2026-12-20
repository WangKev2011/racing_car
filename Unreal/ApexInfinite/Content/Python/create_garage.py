from pathlib import Path
import os
import unreal

assets = unreal.AssetToolsHelpers.get_asset_tools()
source = Path(os.environ["APEX_HDR"])
hdr = unreal.AssetImportTask()
hdr.filename = str(source)
hdr.destination_path = "/Game/Studio"
hdr.automated = True
hdr.save = True
assets.import_asset_tasks([hdr])
cube = unreal.load_asset("/Game/Studio/" + source.stem)
if not isinstance(cube, unreal.TextureCube):
    raise RuntimeError("Showroom reflection cube missing")
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
level = "/Game/Maps/Garage"
if unreal.EditorAssetLibrary.does_asset_exist(level):
    raise RuntimeError("Garage already exists")
levels.new_level(level)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
def place(cls, xyz, rot=(0,0,0)):
    return actors.spawn_actor_from_class(cls, unreal.Vector(*xyz), unreal.Rotator(*rot))
def mesh(name, asset, xyz, scale=(1,1,1)):
    actor = place(unreal.StaticMeshActor, xyz)
    actor.set_actor_label(name)
    actor.static_mesh_component.set_static_mesh(unreal.load_asset(asset))
    actor.set_actor_scale3d(unreal.Vector(*scale))
    return actor
car = mesh("Aventador SVJ", "/Game/Cars/aventador/SM_aventador", (0,0,0))
floor = mesh("Studio floor", "/Engine/BasicShapes/Cube", (0,0,-10), (48,48,.20))
# Dark satin floor and matching photographic environment for the glazing.
surface = assets.create_asset("MI_ShowFloor", "/Game/Studio", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
lib = unreal.MaterialEditingLibrary
lib.set_material_instance_parent(surface, unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"))
lib.set_material_instance_vector_parameter_value(surface,"Color",unreal.LinearColor(.058,.065,.074,1))
floor.static_mesh_component.set_material(0,surface)
backdrop_mat = assets.create_asset("M_StudioPanorama", "/Game/Studio", unreal.Material, unreal.MaterialFactoryNew())
backdrop_mat.set_editor_property("two_sided",True)
backdrop_mat.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_UNLIT)
direction = lib.create_material_expression(backdrop_mat, unreal.MaterialExpressionWorldPosition)
image = lib.create_material_expression(backdrop_mat, unreal.MaterialExpressionTextureSample)
image.texture = cube
image.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
lib.connect_material_expressions(direction,"",image,"Coordinates")
lib.connect_material_property(image,"RGB",unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(backdrop_mat)
dome = mesh("Studio panorama", "/Engine/BasicShapes/Sphere", (0,0,0), (900,900,900))
dome.static_mesh_component.set_material(0,backdrop_mat)
dome.static_mesh_component.set_cast_shadow(False)
unreal.EditorAssetLibrary.save_directory("/Game/Studio",only_if_is_dirty=True)
sky = place(unreal.SkyLight, (0,0,450))
sky.light_component.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
sky.light_component.set_editor_property("cubemap", cube)
sky.light_component.set_editor_property("mobility",unreal.ComponentMobility.MOVABLE)
sky.light_component.set_editor_property("intensity",1.25)
key = place(unreal.DirectionalLight,(240,-300,540))
key.set_actor_rotation(unreal.Rotator(roll=0,pitch=-48,yaw=142),False)
key.light_component.set_editor_property("mobility",unreal.ComponentMobility.MOVABLE)
key.light_component.set_editor_property("intensity",3.6)
fill = place(unreal.RectLight,(150,510,240))
fill.set_actor_label("Soft side fill")
fill.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(fill.get_actor_location(), unreal.Vector(0,0,60)),False)
fill.light_component.set_editor_property("mobility",unreal.ComponentMobility.MOVABLE)
fill.light_component.set_editor_property("source_width",470)
fill.light_component.set_editor_property("source_height",250)
fill.light_component.set_editor_property("intensity",35)
fill.light_component.set_editor_property("attenuation_radius",1500)
eye = unreal.Vector(780,705,219)
aim = unreal.Vector(5,0,58)
angle = unreal.MathLibrary.find_look_at_rotation(eye,aim)
cam = actors.spawn_actor_from_class(unreal.CameraActor, eye, angle)
cam.camera_component.set_editor_property("field_of_view",36)
cam.set_editor_property("auto_activate_for_player",unreal.AutoReceiveInput.PLAYER0)
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye,angle)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode",unreal.GameModeBase)
levels.save_current_level()
unreal.log("APEX_GARAGE_SAVED")
