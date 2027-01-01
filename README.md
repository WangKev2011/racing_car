# 无尽驾驶 · Apex Infinite

**Windows x64 · Unreal Engine 5.9.0**　·　[简体中文](#简体中文) · [English](#english)

从秋名山的樱花树下出发，沿雪山、沙漠一路开进雨林。选一台喜欢的跑车，自己过弯，或者按 **F** 让车沿着 9 公里的环线一直开下去。

Start beneath the cherry blossoms on Mount Akina, cross a snowy pass and the desert, then follow a muddy track into the rainforest. Take the wheel or press **F** to let the car follow the 9 km loop while you enjoy the view.

> 我是个初中生。学用 Orca 时，我想做一款无聊时能打开兜风的小游戏。游戏代码由 AI 生成，车辆和环境素材的作者与许可列在文末。
>
> I’m a middle school student learning Orca. I wanted a game I could open whenever I felt like going for a drive. AI generated the game code. You’ll find the vehicle and scenery credits below.

## 简体中文

### 第一次上路

1. 下载并完整解压工程，安装 **Unreal Engine 5.9.0**。如果从 GitHub 下载源码，还需要 Visual Studio 2022 的「使用 C++ 的游戏开发」工作负载和 Windows SDK。
2. 源码版请右键 [ApexInfinite.uproject](Unreal/ApexInfinite/ApexInfinite.uproject) 生成 Visual Studio 项目文件，编译 `ApexInfiniteEditor Win64 Development`。已有匹配的编辑器模块时可跳过这一步。
3. 双击 `.uproject`，在默认的 **Entry** 关卡点击「播放」。道路和车辆会在游戏启动时生成。首次打开可能需要等待着色器编译。
4. 在车库拖动鼠标环绕看车，点击车型卡片或用 **WASD / 方向键** 换车。选好右上角的「出发地」，点「开始驾驶」或按 **Enter** 打开出发前调校，确认后点「进入驾驶」。

**想先看雪山？** 选「雪路」，车会停在 2.85 公里处，正对远处的山峰。驾驶中按 **Esc** 也能换路段，保留当前车型。

按 **C** 切进座舱，实体仪表显示速度、转速、挡位和换挡灯，挡风玻璃右侧显示半透明路线、弯向和距离。车外视角左上角显示小地图和总里程，右下角显示转速与车速表。按 **F** 开启巡航后，点击仪表上的 **AI** 按钮可在绿色巡航与橙色高速漂移之间切换。

在车库或暂停菜单打开 **设置 → 光照 → 天空**，拖动时间滑块就能改变阳光方向。物理天空默认停在中午，关闭「手动时间」后使用路段和季节的光照。

[完整操作与光追设置](Unreal/ApexInfinite/README.md) · [四区指南与素材出处](docs/four-regions.md)

## English

### Your first drive

1. Extract the entire project and install **Unreal Engine 5.9.0**. To build from GitHub, install Visual Studio 2022 with the **Game development with C++** workload and the Windows SDK.
2. For a source build, right-click [ApexInfinite.uproject](Unreal/ApexInfinite/ApexInfinite.uproject), generate Visual Studio project files, and build `ApexInfiniteEditor Win64 Development`. Skip this step if your copy includes a matching editor module.
3. Open the `.uproject` and click **Play** in the default **Entry** level. The road and cars appear when the game starts. Shader compilation can take a while on first launch.
4. Drag in the garage to orbit the car and click a car tile or use **WASD / Arrow keys** to switch models. Choose a starting point under **出发地** in the upper right, then click **开始驾驶** (Start driving) or press **Enter** to open pre-drive setup and select **进入驾驶** (Drive).

**Looking for the snow peaks?** Choose **雪路** (Snow Pass) to start facing the mountains at km 2.85. Press **Esc** during a drive to jump to another region in the same car.

Press **C** for the cockpit view. The physical instruments show speed, RPM, gear and shift lights, while the windshield projects the upcoming route and turn cue. Press **F** to cruise, then click the **AI** badge on the gauge or cockpit cluster to toggle high-speed drifting.

Open **设置 → 光照 → 天空** (Settings → Lighting → Sky) in the garage or pause menu. Drag the time slider to move the sun. Physical sky starts at noon. Turn off **手动时间** (Manual time) to follow the region and season.

[Controls and ray tracing settings](Unreal/ApexInfinite/README.md) · [Route guide and asset sources](docs/four-regions.md) (both in Chinese)

## 操作 · Controls

| 按键 / Key | 操作 | Action |
| --- | --- | --- |
| **W / S** | 加速 / 刹车，停稳后继续按 S 倒车 | Accelerate / brake. Hold S after stopping to reverse. |
| **A / D** | 左转 / 右转 | Steer left / right |
| **Space** | 手刹 | Handbrake |
| **Shift** | 高速加速 | Boost |
| **F** | 按一次进入巡航，再按一次或拉手刹接管 | Press once to cruise, again or pull handbrake to take over |
| **点击 AI** | 智驾中切换绿色巡航和橙色高速漂移 | Click the AI badge to toggle cruise and high-speed drifting |
| **C** | 切换视角 | Cycle cameras |
| **Tab** | 驾驶中切换车型 | Switch cars while driving |
| **R** | 回到路面 | Reset to the road |
| **Esc** | 暂停、换路段或返回车库 | Pause, change region or return to the garage |
| **M** | 静音或恢复声音 | Toggle sound |

### 漂移实时完美度 · Real-time drift rating

手动漂移时，右下角的**完美度**按角度、路线、回正和保速实时打分，满分 100，并配有随分数增长的刻度弧与结算脉冲动效（95 分以上或刷新本次最佳时触发金色火花）。缓弯不用大甩尾。累计积分另算，有效侧滑满 0.70 秒才起分。智能驾驶不参与评分。

During a manual drift, the lower-right dial rates angle control, road position, exit alignment and speed retention out of 100 with a live radial arc and settlement animation (golden sparks at 95+ or a new session best). A gentle bend rewards a smaller angle. Cumulative points start at 0.70 seconds of sustained slip. AI drifts earn neither ratings nor points.

## 四区环线 · The 9 km loop

| 路段 / Region | 出发点 / Start | 沿途风景 | What to look for |
| --- | ---: | --- | --- |
| 秋名山 · Mount Akina | 0.00 km | 樱花拱廊、神社和远处的富士山 | Cherry blossoms, a shrine and glimpses of Mount Fuji |
| 雪路 · Snow Pass | 2.85 km | 积雪山路、霜白杉林和山脊 | Snow-covered bends, frosted conifers and ridgelines |
| 沙漠 · Desert | 5.24 km | 红砂坡和岩拱 | Red dunes and rock arches |
| 雾泽雨林 · Misty Rainforest | 6.98 km | 浅水飞溅、压弯的草叶和两道泥印 | Water spraying off the tires, grass bending under the wheels and twin tracks in the mud |

秋名山、雪路和沙漠的路面宽 11.6 米，雨林土路宽 8.8 米。进入和离开雨林时路宽平滑过渡，换车不影响路宽。路肩可以行驶，主要建筑设有碰撞。

The road is 11.6 m wide in Akina, the snow region and the desert. It narrows smoothly to 8.8 m in the rainforest and widens on exit. Changing cars keeps the same road width. You can drive on the shoulders, and major buildings block the car.

## 车库 · Garage

| 车位 / Slot | 品牌与型号 / Car | 车位 / Slot | 品牌与型号 / Car |
| --- | --- | --- | --- |
| 1 | Bugatti Divo | 5 | Lamborghini Aventador Roadster |
| 2 | Lamborghini V12 Vision Gran Turismo | 6 | McLaren 600LT |
| 3 | Mercedes-AMG GT3 | 7 | Ferrari LaFerrari |
| 4 | Porsche 911 Carrera 4S | 8 | Pagani Utopia |

每台车可保存五套改装方案。前四台车沿用原存档标识，新增四台车各有独立的方向盘、轮组和座舱视点。

Each car has five tuning slots. The first four keep their original save IDs. The four additions each have their own steering wheel, wheel assemblies and cockpit viewpoint.

## 素材与出处 · Credits

车辆模型由玩家提供。我们调整了新增车型的坐标、比例和材质，拆分车轮与方向盘，并简化了部分网格。游戏直接使用已导入的 UE 资产。公开仓库和分享包均不含本地建模原档、第三方原始下载包或个人存档。

The player supplied the vehicle models. We adjusted the axes, scale and materials of the four additions, separated the wheels and steering wheels, and simplified some meshes. The game uses imported UE assets. The public repository and shared project archive omit the original modeling files, third-party download packages and personal saves.

[转换脚本与来源记录 / Conversion scripts and provenance](Unreal/ApexInfinite/SourceArt/ReplacementPipeline/) · [游戏车辆资产 / In-game car assets](Unreal/ApexInfinite/Content/Cars/)

| 车辆 / Vehicle | 作者或来源 / Creator or source | 许可与说明 / License and notes |
| --- | --- | --- |
| Lamborghini Aventador Roadster | `lamborghini-aventador-roadster-wwwvecarzcom` | 原模型带硬顶 / Supplied with the hardtop fitted |
| [2019 McLaren 600LT](https://sketchfab.com/3d-models/2019-mclaren-600lt-3eac09c5ff3646fb94709bc1b31b1943) | Ddiaz Design | [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)，改编模型沿用该许可 / Same license for the adapted model |
| [Ferrari LaFerrari](https://sketchfab.com/3d-models/ferrari-laferrari-f75b682bb0de4a14b3b6c1f52862ca48) | SC | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| [Pagani Utopia 2023](https://sketchfab.com/3d-models/pagani-utopia-2023-4787fa901db1454bb971ba83739d1de6) | zirodesign | [Sketchfab Standard](Unreal/ApexInfinite/SourceArt/External/ReplacementVehicles/pagani-utopia-2023/source/license.txt) |

### 山景 · Mountains

- [Mount Fuji Volcano Wide Area Model - Japan](https://sketchfab.com/3d-models/mount-fuji-volcano-wide-area-model-japan-2bc48894d5c0496eb83d7b0eaf529499) — Nate Loper · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
- [Snow Mountain Pack 01](https://sketchfab.com/3d-models/snow-mountain-pack-01-8860df71b32e47eaa20d239b91aad940) — perryfactor6177258 · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

我们以峰顶为中心重定位顶点，拔高山体，降低地块边缘，并调整山体颜色和雾色。秋名山路段取材于日本山路风景，未直接使用榛名山地形 STL。

We recentered the vertices around each summit, increased the relief, tapered the terrain edges and adjusted the mountain and fog colors. The Mount Akina section draws on Japanese mountain scenery without directly using the Mount Haruna terrain STL.

### 环境素材 · Environment assets

以下环境图和纹理来自 [Poly Haven](https://polyhaven.com/license)，按 CC0 发布。

The following environment maps and textures are CC0 assets from Poly Haven.

| 用途 / Use | 素材 / Assets |
| --- | --- |
| 天空与远景 / Skies and distant scenery | [Kiara 1 Dawn](https://polyhaven.com/a/kiara_1_dawn), [Alps Field](https://polyhaven.com/a/alps_field), [Kloppenheim 06](https://polyhaven.com/a/kloppenheim_06), [Drakensberg Solitary Mountain](https://polyhaven.com/a/drakensberg_solitary_mountain) |
| 车库车漆与玻璃反射 / Garage paint and glass reflections | [Modern Buildings 2](https://polyhaven.com/a/modern_buildings_2) |
| 车身反射 / Body reflections (`reflection.jpg`) | [Spruit Sunrise](https://polyhaven.com/a/spruit_sunrise) |
| 路面与地形 / Road and terrain | [Asphalt 02](https://polyhaven.com/a/asphalt_02), [Rocky Terrain 02](https://polyhaven.com/a/rocky_terrain_02) |

自然景观还使用了 Poly Haven 和 ambientCG 的 CC0 贴图、HDRI 与植物模型。工程脚本生成了叶簇图集和基于照片的地标 PBR 贴图。详见[素材与作者清单](Unreal/ApexInfinite/SourceArt/Natural/CREDITS.md)。

The scenery also uses CC0 textures, HDRIs and plant models from Poly Haven and ambientCG. Project scripts generated foliage atlases and photo-based PBR textures for landmarks. See the [full asset and artist credits](Unreal/ApexInfinite/SourceArt/Natural/CREDITS.md).
