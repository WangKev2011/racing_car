# 无尽驾驶 · 四区路线与雪山

想直接看雪山，在车库右上角的「出发地」点 **雪路**。车会停在 **2.85 km** 处，镜头从车尾朝山峰取景。可拖动鼠标环绕观察，双击恢复展示角度。点击「直接上路」或按 **Shift+Enter** 出发。想先调车可以按 **Enter** 进入「出发前调校」。行驶中按 **Esc**，在「切换路段并继续驾驶」下选择目的地，车辆会从对应位置静止起步。切换路段保留当前车型，跳过的距离不计入累计里程。

## 一圈 9 公里

| 大区 | 本圈里程 | 菜单出发点 | 沿途特征 |
| --- | --- | --- | --- |
| 01 秋名山 | 0–2.60 km | 0.00 km | 樱花紧邻公路两侧成排生长。沿途有红枫、杉林、茶屋与神社，穿出樱廊能看到蓝色路牌和远峰。 |
| 02 雪路 | 2.60–4.70 km | 2.85 km | 路面逐渐覆雪，山坡和林地转为霜白，远处有主峰与两侧山脊。 |
| 03 沙漠 | 4.70–6.80 km | 5.24 km | 雪峰隐入地形，红砂和岩块沿坡脚分布。 |
| 04 雾泽雨林 | 6.80–9.00 km | 6.98 km | 平坦泥路从阔叶林间穿过。两侧没有护栏，草丛探入路面，沿线有零星浅泥潭。 |

**导航**随车头转动。按 **C** 切到座舱，前挡风玻璃上的半透明投影显示车速、车头箭头、前方路线、弯型和距离。仪表保留车速、转速、挡位和换挡灯。车外地图在左上角，弯道提示在屏幕上方中央。两种导航都显示当前大区和环线位置。

**路宽**由路段决定。秋名山、雪路和沙漠路面宽 **11.6 米**，雨林土路宽 **8.8 米**，出入雨林时平滑过渡。换车不会改变路宽。铺装外的路肩可以行驶，靠近主要建筑时要避开其占地范围。

四个车轮都能压弯草叶，经过雾泽雨林的浅水时各自溅起水花。后轮在泥地上留下双轮印，重置车辆或驶出雨林会清除。气候随里程自动变化。

[分区代码](../Unreal/ApexInfinite/Source/ApexInfinite/ApexRegions.h)使用道路中心线里程。相邻大区在 2.60、4.70、6.80 km 分界前后各 125 m 渐变。最后 250 m 从雨林过渡到秋名山，跨圈时回到沥青路面。菜单出发点避开了渐变带。

## 雪山与地形出处

秋名山路段参考日本山路风貌。富士山用于远景构图，路线和视线均为游戏设计。榛名山 `dem.stl` 仅供地形参考，未作为赛道网格导入。可查阅[日本国土地理院的榛名山、榛名湖三维地形](https://maps.gsi.go.jp/index_3d.html?z=12&lat=36.48&lon=138.905&pxsize=512&base=std&ls=std)、[导出说明](https://maps.gsi.go.jp/3d/help/help.html)和[使用条件](https://maps.gsi.go.jp/help/use.html)。

| 原作 | 作者 | 许可 |
| --- | --- | --- |
| [Mount Fuji Volcano Wide Area Model - Japan](https://sketchfab.com/3d-models/mount-fuji-volcano-wide-area-model-japan-2bc48894d5c0496eb83d7b0eaf529499) | Nate Loper | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| [Snow Mountain Pack 01](https://sketchfab.com/3d-models/snow-mountain-pack-01-8860df71b32e47eaa20d239b91aad940) | perryfactor6177258 | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |

两套 [glTF](https://sketchfab.com/features/gltf) 模型均以峰顶为中心重定位顶点，拔高地形，缓降地块边缘，再为远景重新着色并加雾。[雪山导入脚本](../Unreal/ApexInfinite/Content/Python/import_snow_peaks.py)生成三个静态网格，[雪山布置代码](../Unreal/ApexInfinite/Source/ApexInfinite/ApexSnowPeaks.cpp)将其放在五处，按距离设置不同的视差。转弯时山峰会移出视野，进入沙漠前逐渐降到地形后方，回到秋名山时重新出现。远峰不参与碰撞、投影或光追。

## 路面与植被

[四区素材清单](../Unreal/ApexInfinite/SourceArt/External/FourRegions/manifest.json)记录本地建模原档和校验值。游戏使用已导入的 UE 资产，无需下载原始资源。下表素材来自 Poly Haven，采用 [CC0](https://polyhaven.com/license)。已有的地表、树木图集和环境光素材另见[自然景物出处](../Unreal/ApexInfinite/SourceArt/Natural/CREDITS.md)。

| 用途 | 资源 |
| --- | --- |
| 秋名山沿坡岩壁 | [Mountainside](https://polyhaven.com/a/mountainside) |
| 沙漠坡脚碎岩 | [Namaqualand Rocks 01](https://polyhaven.com/a/namaqualand_rocks_01) |
| 雨林低矮阔叶和树根 | [花烛 Anthurium Botany 01](https://polyhaven.com/a/anthurium_botany_01)、[圆叶竹芋 Calathea Orbifolia 01](https://polyhaven.com/a/calathea_orbifolia_01)、[盘根 Root Cluster 01](https://polyhaven.com/a/root_cluster_01) |
| 沥青、雪和湿泥路面 | [Asphalt 04](https://polyhaven.com/a/asphalt_04)、[Snow 05](https://polyhaven.com/a/snow_05)、[Muddy Tracks](https://polyhaven.com/a/muddy_tracks) |

[Blender 处理脚本](../Unreal/ApexInfinite/SourceArt/Blender/build_regions.py)处理五种模型和雪、泥贴图。[UE 导入脚本](../Unreal/ApexInfinite/Content/Python/import_regions.py)生成三档 LOD，并将已有沥青、雪和泥整合到 `/Game/World/Regions/M_ApexRegionalTrack`。道路网格用 UV1 传递雪和泥的权重，UV2 和 UV3 组合出本圈里程，使浅泥潭跨越分块时仍停留在原地。雪地原文件的预览天空缺少对应 HDR，可打开改用工程阴天环境光的 `snow_05_preview.blend`（仅本地建模工作区），地面材质和原文件不变。

### 备用素材

[Japanese Stone Wall](https://polyhaven.com/a/japanese_stone_wall)、[Fir Tree 01](https://polyhaven.com/a/fir_tree_01) 和 [Namaqualand Cliff 01](https://polyhaven.com/a/namaqualand_cliff_01) 已入库，本轮四区导入脚本未使用。石墙缺少的预览 HDR 不影响四张材质图。冷杉的 15 张颜色、法线和粗糙度贴图从 16 位量化为 8 位，源模型的九个主网格使用 `UVMap` 面角向量属性。

早期资料还列有 Valery.Li 的[小叶榕](https://sketchfab.com/3d-models/chinese-banyan-ficus-microcarpa-2a0dbcdf8f5d48f5ad79987c7a8170ce)、-X-ScornGames 的[芭蕉](https://sketchfab.com/3d-models/banana-x-plant-iii-55724c2a844647328c90145edb27ef66)以及 Poly Haven 的[箭袋树](https://polyhaven.com/a/quiver_tree_02)。这三项仅为选型参考，运行游戏无需下载。
