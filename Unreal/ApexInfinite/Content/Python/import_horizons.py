"""Build the native spherical background from the four panoramas used by world-sky.ts."""
from pathlib import Path
import unreal

source = Path(unreal.Paths.project_dir()).resolve().parents[1] / "public" / "scenery"
folder = "/Game/World/Horizon"
lib = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
pano = {"Alps": "alps_field", "Clouds": "kloppenheim_06", "Desert": "drakensberg_solitary_mountain", "Dawn": "kiara_1_dawn"}
for name in pano.values():
    if unreal.EditorAssetLibrary.does_asset_exist(folder + "/" + name):
        continue
    task = unreal.AssetImportTask()
    task.filename = str(source / (name + ".jpg"))
    task.destination_path = folder
    task.automated = task.replace_existing = task.save = True
    tools.import_asset_tasks([task])
path = folder + "/M_RoadHorizon"
mat = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else tools.create_asset("M_RoadHorizon",folder,unreal.Material,unreal.MaterialFactoryNew())
lib.delete_all_material_expressions(mat)
mat.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided",True)
mat.set_editor_property("is_sky",True)
def make(kind):
    return lib.create_material_expression(mat,kind)
inputs = {"ViewDir": make(unreal.MaterialExpressionCameraVectorWS)}
for key, name in pano.items():
    tex=make(unreal.MaterialExpressionTextureObject)
    tex.set_editor_property("texture",unreal.load_asset(folder+"/"+name))
    inputs[key]=tex
for name in ["Sand","Autumn","Winter"]:
    param=make(unreal.MaterialExpressionScalarParameter)
    param.set_editor_property("parameter_name",name)
    inputs[name]=param
blend=make(unreal.MaterialExpressionCustom)
params=[]
for key in inputs:
    p=unreal.CustomInput()
    p.set_editor_property("input_name",key)
    params.append(p)
blend.set_editor_property("inputs",params)
blend.set_editor_property("output_type",unreal.CustomMaterialOutputType.CMOT_FLOAT3)
blend.set_editor_property("code", """
float3 d=normalize(-ViewDir);
float u=atan2(d.y,d.x)/6.2831853;
float v=asin(clamp(d.z,-1.0,1.0))/3.14159265;
float3 mountain=Texture2DSample(Alps,AlpsSampler,float2(u+.49,.49-v*1.43)).rgb;
float3 clouds=Texture2DSample(Clouds,CloudsSampler,float2(u+.5,.495-v*1.23)).rgb;
float3 dry=Texture2DSample(Desert,DesertSampler,float2(u+.52,.494-v*.85)).rgb;
float3 gold=Texture2DSample(Dawn,DawnSampler,float2(u+.55,.49-v*.74)).rgb;
float3 photo=lerp(mountain,clouds,smoothstep(.27,.36,d.z));
photo=lerp(lerp(photo,gold,Autumn*.72),dry,Sand);
float luminance=dot(photo,float3(.2126,.7152,.0722));
float frost=(1.0-smoothstep(.04,.25,d.z))*(.29+.42*smoothstep(.10,.58,luminance));
float3 cold=lerp(luminance*float3(.81,.95,1.10),float3(.73,.82,.89),frost*(1.-.60*Sand));
photo=lerp(photo,cold,Winter);
float haze=.14*(1.0-smoothstep(-.015,.1,d.z));
return lerp(photo*1.23,float3(.67,.75,.79),haze);
""")
for name, node in inputs.items():
    assert lib.connect_material_expressions(node,"",blend,name)
assert lib.connect_material_property(blend,"",unreal.MaterialProperty.MP_EMISSIVE_COLOR)
unreal.EditorAssetLibrary.save_loaded_asset(mat)
unreal.log_warning("APEX_HORIZON_READY")

