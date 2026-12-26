"""Import only the five small roadside models and the two regional road surfaces.
Run SourceArt/Blender/build_regions.py first, then use -ExecutePythonScript.
"""
from pathlib import Path
import sys
import unreal
sys.path.insert(0, str(Path(__file__).resolve().parent))
from apex_import import import_file, import_single_mesh, update_mesh, set_mesh_lods
from apex_material import fresh_material, const, tex_sample, mul
import build_natural_assets as nat

src = Path(unreal.Paths.project_dir()).resolve() / "Intermediate/Regions"
folder = "/Game/World/Regions"
lib = unreal.MaterialEditingLibrary
prop = unreal.MaterialProperty
editor = unreal.EditorAssetLibrary
static = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)


road_only = "-RegionRoadOnly" in unreal.SystemLibrary.get_command_line()


def texture(name, data=False):
    path = folder + "/Textures"
    file = src / ("T_" + name + ".png")
    if not road_only:
        import_file(file, path)
    t = unreal.load_asset(path + "/" + file.stem)
    if not t:
        raise RuntimeError(str(file))
    if not road_only:
        nat.configure_texture(t, file.stem, 'arm' if data else 'color', card=name in ('Anthurium','Calathea'))
    return t


def plant(key):
    leaf = key in ("Anthurium","Calathea")
    name = "SM_Region_" + key
    mat = fresh_material("M_Region_"+key, folder)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", leaf or key == 'RockFace')
    diff = tex_sample(mat, -950,-240,texture(key))
    if leaf:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        lib.connect_material_property(diff,"A",prop.MP_OPACITY_MASK)
        sub = mul(mat,-400,130,diff,("RGB",),const(mat,-800,260,.38),("",))
        lib.connect_material_property(sub,"",prop.MP_SUBSURFACE_COLOR)
    tint = nat.inst_tint(mat,-1200,360)
    color = mul(mat,-420,-250,diff,("RGB",),tint,("",))
    lib.connect_material_property(color,"",prop.MP_BASE_COLOR)
    lib.connect_material_property(const(mat,-300,220,.49 if leaf else .86),"",prop.MP_ROUGHNESS)
    lib.connect_material_property(const(mat,-300,340,.24),"",prop.MP_SPECULAR)
    editor.save_loaded_asset(mat,False)
    staging = folder + "/Import_" + key
    temp = import_single_mesh(src/(name+".glb"), staging)
    mesh = update_mesh(temp, folder+"/"+name,static)
    mesh.set_material(0,mat)
    lods = set_mesh_lods(mesh,[(1.,1.),(.52,.09),(.20,.036)],static)
    editor.save_loaded_asset(mesh,False)
    if editor.does_directory_exist(staging):
        editor.delete_directory(staging)
    unreal.log("APEX_REGION "+key+" "+str(lods)+" extent "+str(mesh.get_bounding_box()))


# The road mesh stores snow and mud weights per station in UV1. Profile calculations
# are continuous across tile boundaries, including when the car is travelling backwards.
profile = """
float2 UV = LocalUV + float2(0., Phase.x);
float2 trackUV = UV * float2(.88,.79);
float3 mud = Texture2DSample(Mud, MudSampler, trackUV).rgb;
float3 snow = Texture2DSample(Snow, SnowSampler, UV*.82).rgb;
float3 mudInfo = Texture2DSample(MudD, MudDSampler, trackUV).rgb;
float3 snowInfo = Texture2DSample(SnowD, SnowDSampler, UV*.82).rgb;
float offset = abs(UV.x*4.8 - 5.8);
float jitter = .044*sin(UV.y*2.10172548)+.08*sin(UV.y*.43039819)+.065*(mudInfo.r-.5);
float wheel = 1.-smoothstep(.19,.61,abs(offset-.82+jitter));
float edges = smoothstep(1.26,1.84,offset+(snowInfo.r-.5)*.49);
float ice = saturate(Zone.x) * saturate(.66 + .46*edges - .55*wheel + .11*(snowInfo.r-.5));
float earth = saturate(Zone.y);
float moisture = (1.-smoothstep(.22,.64,mudInfo.b)) * (.31+.68*wheel);
// The cell is derived from lap distance, not world UVs, so a pool does not
// slide under the car or get sliced at the 200 m streaming tile boundaries.
float passWeight = saturate(Route.x);
float verge = passWeight*smoothstep(1.38,1.93,offset+.12*(mudInfo.g-.5));
float pool=0., shore=0.;
[branch] if (earth>.04)
{
    float st = Phase.y*100. + Route.y;
    float k = floor((st-6994.)/81.+.5);
    float3 r = frac((k+1.) * float3(.69273,.41521,.75683) + float3(.913,.112,.115));
    float2 q = float2(UV.x*4.8-5.8 - (r.x-.5)*2.0, st - (6994.+81.*k) - (r.y-.5)*28.);
    q.x += .17*sin(q.y*1.8) + .12*cos(q.y*3.9) + q.y*(r.z-.5)*.38;
    float2 t = q/float2(.53+.56*r.z,2.4+3.95*r.x);
    float rim = min(length(t),length((t-float2(.78,-.36))*float2(1.84,1.44)));
    rim += .13*sin(q.x*4.6+q.y) + .28*(mudInfo.b-.5)+.075*(mudInfo.r-.5);
    pool = 1.-smoothstep(.89,1.05,rim);
    shore = 1.-smoothstep(.85,1.38,rim);
}
"""
def road():
    mat = fresh_material("M_ApexRegionalTrack",folder)
    uv = nat.uv_node(mat,-2000,-440)
    vc = lib.create_material_expression(mat,unreal.MaterialExpressionVertexColor,-2000,-310)
    pos = lib.create_material_expression(mat,unreal.MaterialExpressionWorldPosition,-2000,-180)
    wet = nat.scalar_param(mat,-2000,-40,"Wetness",.22)
    bright = nat.scalar_param(mat,-2000,80,"Brightness",.68)
    nstr = nat.scalar_param(mat,-2000,200,"NormalStrength",1.)
    nodes = {}
    for i,(name,tex) in enumerate([
        ('ADiff',nat.T("asphalt_04_diffuse_4k")),('ANorm',nat.T("asphalt_04_nor_dx_4k")),
        ('AArm',nat.T("asphalt_04_arm_4k")),('Mud',texture("Mud")),('Snow',texture("Snow")),
        ('MudD',texture('Mud_Data',True)),('SnowD',texture('Snow_Data',True))]):
        nodes[name]=nat.tex_obj(mat,-1650,120*i-450,tex)
    inputs=[("Route",nat.uv_node(mat,-2100,630,3),""),("LocalUV",uv,""),("Phase",nat.uv_node(mat,-2100,495,2),""),("Zone",nat.uv_node(mat,-2100,360,1),""),("VC",vc,"RGB"),("P",pos,""),
            ("Wetness",wet,""),("Brightness",bright,""),("NormalStrength",nstr,"")]
    inputs += [(name,node,"") for name,node in nodes.items()]
    def output(y,code,kind,target):
        node=nat.custom_output(mat,-950,y,inputs,profile+code,kind)
        if not lib.connect_material_property(node,"",target):
            raise RuntimeError(str(target))
    output(-1000,nat.ASPHALT_COLOR_CODE.replace("return col;", """
float3 hardPack = max(snow * float3(.81,.88,.97),float3(.34,.39,.45));
float3 soil = mud * float3(.76,.70,.58) * (1.-.26*wheel-.23*moisture);
float lum = dot(col,float3(.213,.715,.072));
col = lerp(col,lerp(col,lum.xxx,.55)*float3(.66,.70,.74),passWeight);
col = lerp(col,col*float3(1.27,1.11,.89)+float3(.026,.022,.014),verge*.69);
soil = lerp(soil*(1.-.37*shore),float3(.060,.044,.026) + mud*.10,pool);
return lerp(lerp(col,hardPack,ice),soil,earth);"""),nat.F3,prop.MP_BASE_COLOR)
    output(0,nat.ASPHALT_ROUGH_CODE.replace("return lerp(r, 0.07, patch);","""
float roadRough = lerp(r,.22,patch);
float soilRough = lerp(lerp(clamp(mudInfo.b,.52,.92),.24,moisture+shore*.21),.085,pool);
return lerp(lerp(roadRough,clamp(snowInfo.b,.48,.93),ice),soilRough,earth);"""),nat.F1,prop.MP_ROUGHNESS)
    output(1000,nat.ASPHALT_NORMAL_CODE.split("return normalize")[0]+"""
float2 slope = lerp(lerp(nn.xy * strength,(snowInfo.xy*2.-1.)*.64,ice),(mudInfo.xy*2.-1.)*.92,earth);
slope *= 1.-.984*pool;
return normalize(float3(slope,max(.28,sqrt(saturate(1.-dot(slope,slope))))));""",nat.F3,prop.MP_NORMAL)
    lib.connect_material_property(const(mat,-320,990,.38),"",prop.MP_SPECULAR)
    editor.save_loaded_asset(mat,False)
    unreal.log("APEX_REGION Track ready")


road()
if "-RegionSky" in unreal.SystemLibrary.get_command_line():
    nat.make_sky()
if not road_only:
    for k in ("Anthurium","Calathea","Roots","Outcrop","RockFace"):
        plant(k)
editor.save_directory(folder,only_if_is_dirty=True)
unreal.log("APEX_REGION DONE")
