# 无尽驾驶 · Apex Infinite

Windows 桌面驾驶游戏，使用 Unreal Engine 5.9.0。请先完整解压工程。如果从 GitHub 获取源码，先安装 Visual Studio 的「使用 C++ 的游戏开发」工作负载和 Windows SDK，生成项目文件并编译 `ApexInfiniteEditor Win64 Development`。双击 [ApexInfinite.uproject](Unreal/ApexInfinite/ApexInfinite.uproject) 打开工程，在默认关卡按「播放」。[桌面版说明](Unreal/ApexInfinite/README.md)包含完整操作、光追设置和素材制作流程。

在车库拖动鼠标可环绕看车。用 **Tab** 切车，**C** 切换视角，**W / S** 加速或刹车，**A / D** 转向，**Space** 拉手刹，**Shift** 高速加速，**F** 切换智能驾驶，**R** 回到路面。座舱仪表显示车速、转速、挡位和换挡灯。前挡风玻璃上的半透明导航显示随行路线、下一弯方向和距离。车外视角的地图仍在左上角。

## 四区与雪山

想直接看雪山，在车库右上角的「出发地」点 **雪路**，镜头会从车尾望向前方的山峰。点「开始驾驶」从 **2.85 km** 处出发。驾驶中按 **Esc** 也能选择路段并立即继续驾驶。

每圈 9 公里，依次经过秋名山、雪路、沙漠和雾泽雨林。秋名山路旁两侧都有樱花。雨林里，四轮经过浅水会溅起水花，驶过草丛会压弯草叶，后轮在泥地上留下两道车辙。

主路宽度为当前车型含后视镜宽度的 **5/3**（约 3.38–3.93 米），两侧路肩也能开。主要建筑按占地范围参与碰撞。各段里程、入口和素材出处见[四区指南](docs/four-regions.md)。

## 车库

| 车位 | 品牌与型号 | 车位 | 品牌与型号 |
| --- | --- | --- | --- |
| 1 | Bugatti Divo | 5 | Lamborghini Aventador Roadster |
| 2 | Lamborghini V12 Vision Gran Turismo | 6 | McLaren 600LT |
| 3 | Mercedes-AMG GT3 | 7 | Ferrari LaFerrari |
| 4 | Porsche 911 Carrera 4S | 8 | Pagani Utopia |

每车独立保存五套改装方案。原四车继续使用原有存档标识。新增车使用各自的方向盘、轮组和座舱视点。

## 素材与出处

车辆由玩家提供。转换脚本、绑定及来源记录在 [ReplacementPipeline](Unreal/ApexInfinite/SourceArt/ReplacementPipeline/)，游戏直接使用 [Content/Cars](Unreal/ApexInfinite/Content/Cars/) 中的 UE 资产。公开版和同学用的工程包不含本地建模原档、第三方原始下载包和个人存档。对新增车辆做了坐标与比例转换、车轮与方向盘拆分、材质适配，部分网格做了简化。

- Lamborghini Aventador Roadster 来自提供的 `lamborghini-aventador-roadster-wwwvecarzcom` 素材包，原模型带硬顶。
- [2019 McLaren 600LT](https://sketchfab.com/3d-models/2019-mclaren-600lt-3eac09c5ff3646fb94709bc1b31b1943) 由 Ddiaz Design 制作，原包标注 [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)，改编模型沿用该许可。
- [Ferrari LaFerrari](https://sketchfab.com/3d-models/ferrari-laferrari-f75b682bb0de4a14b3b6c1f52862ca48) 由 SC 制作，原包标注 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。
- [Pagani Utopia 2023](https://sketchfab.com/3d-models/pagani-utopia-2023-4787fa901db1454bb971ba83739d1de6) 由 zirodesign 制作，原包附 [Sketchfab Standard 说明](Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/pagani-utopia-2023/source/license.txt)。

远景雪山采用 Nate Loper 的 [Mount Fuji Volcano Wide Area Model - Japan](https://sketchfab.com/3d-models/mount-fuji-volcano-wide-area-model-japan-2bc48894d5c0496eb83d7b0eaf529499) 和 perryfactor6177258 的 [Snow Mountain Pack 01](https://sketchfab.com/3d-models/snow-mountain-pack-01-8860df71b32e47eaa20d239b91aad940)，均采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。游戏以峰顶为中心重定位顶点，拔高地形，缓降地块边缘，并加入雾色和重新着色。秋名山路段取材于山路景观，未直接采用榛名山地形 STL。

原始环境图和表面纹理由 [Poly Haven](https://polyhaven.com/license) 提供，按 CC0 发布。

- [Kiara 1 Dawn](https://polyhaven.com/a/kiara_1_dawn)、[Alps Field](https://polyhaven.com/a/alps_field)、[Kloppenheim 06](https://polyhaven.com/a/kloppenheim_06)、[Drakensberg Solitary Mountain](https://polyhaven.com/a/drakensberg_solitary_mountain) 用于天空和远景。
- 车库车漆与玻璃使用 [Modern Buildings 2](https://polyhaven.com/a/modern_buildings_2) 的建筑广场 HDR 环境反射。
- reflection.jpg 来自 [Spruit Sunrise](https://polyhaven.com/a/spruit_sunrise)，用于车身反射。
- [Asphalt 02](https://polyhaven.com/a/asphalt_02) 和 [Rocky Terrain 02](https://polyhaven.com/a/rocky_terrain_02) 用于路面与地形。
- 桌面版自然景物升级使用 Poly Haven 与 ambientCG 的 CC0 贴图/HDRI/植物模型，以及仓库内脚本合成的叶簇卡片图集与照片 PBR 地标贴图。来源与作者见 `Unreal/ApexInfinite/SourceArt/Natural/CREDITS.md`。
