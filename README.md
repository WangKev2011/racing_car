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
4. 在车库拖动鼠标环绕看车，按 **Tab** 换车。选好右上角的「出发地」，点「直接上路」或按 **Shift+Enter**。想先调车可按 **Enter** 打开「出发前调校」，调好后点「进入驾驶」。

**想先看雪山？** 选「雪路」，车会停在 2.85 公里处，正对远处的山峰。驾驶中按 **Esc** 也能换路段，保留当前车型。

**只想看风景？** 上路按 **F** 巡航，再按 **H** 隐藏界面，沿途按 **C** 换视角。再按 **H** 或接管车辆即可恢复显示。座舱里的实体仪表始终保留。

按 **C** 切进座舱，仪表显示速度、转速、挡位和换挡灯。挡风玻璃同步显示车速、路线、弯型和距离。车外视角的弯道提示在屏幕上方中央。左上角小地图下方分别显示环线位置和实际行驶里程。急弯和发卡弯会按车速提前约 3 秒高亮，低速时至少提前 60 米。

[完整操作与光追设置](Unreal/ApexInfinite/README.md) · [四区指南与素材出处](docs/four-regions.md)

## English

### Your first drive

1. Extract the entire project and install **Unreal Engine 5.9.0**. To build from GitHub, install Visual Studio 2022 with the **Game development with C++** workload and the Windows SDK.
2. For a source build, right-click [ApexInfinite.uproject](Unreal/ApexInfinite/ApexInfinite.uproject), generate Visual Studio project files, and build `ApexInfiniteEditor Win64 Development`. Skip this step if your copy includes a matching editor module.
3. Open the `.uproject` and click **Play** in the default **Entry** level. The road and cars appear when the game starts. Shader compilation can take a while on first launch.
4. Drag in the garage to orbit the car and press **Tab** to switch cars. Choose a starting point under **出发地** in the upper right. Click **直接上路** (Drive now) or press **Shift+Enter**. To adjust handling first, press **Enter** for **出发前调校** (Pre-drive setup), then select **进入驾驶** (Drive).

**Looking for the snow peaks?** Choose **雪路** (Snow Pass) to start facing the mountains at km 2.85. Press **Esc** during a drive to jump to another region in the same car.

**Just here for the scenery?** Press **F** to cruise, **H** to hide the overlay and **C** to cycle cameras. Press **H** again or take over to bring the overlay back. The physical instruments remain visible in the cockpit.

Press **C** for the cockpit view. The instruments show speed, RPM, gear and shift lights. The windshield shows speed, route, turn type and distance. Outside the car, turn cues appear at the top center. Under the minimap, the first reading is your position on the loop and the second is distance driven. The turn arrow highlights tight bends and hairpins about three seconds in advance, with at least 60 m of warning at low speeds.

[Controls and ray tracing settings](Unreal/ApexInfinite/README.md) · [Route guide and asset sources](docs/four-regions.md) (both in Chinese)

## 操作 · Controls

| 按键 / Key | 操作 | Action |
| --- | --- | --- |
| **W / S** | 加速 / 刹车，停稳后继续按 S 倒车 | Accelerate / brake. Hold S after stopping to reverse. |
| **A / D** | 左转 / 右转 | Steer left / right |
| **Space** | 手刹 | Handbrake |
| **Shift** | 高速加速 | Boost |
| **F** | 按一次进入巡航，再按一次接管 | Press once to cruise, again to take over |
| **G** / **AI** | 智驾中切换巡航和高速漂移 | Switch between cruise and high-speed drifting while assisted |
| **H** | 隐藏或显示驾驶界面 | Hide or show the driving overlay |
| **C** | 切换视角 | Cycle cameras |
| **Shift+Enter / Enter** | 车库直接上路 / 出发前调校 | Drive now / open pre-drive setup in the garage |
| **Tab / Shift+Tab** | 车库下一辆 / 上一辆 | Next / previous car in the garage |
| **R** | 回到路面 | Reset to the road |
| **Esc** | 暂停、收藏位置、换路段或返回车库 | Pause, save a spot, change region or return to the garage |
| **M** | 静音或恢复声音 | Toggle sound |

**手柄**　左摇杆转向，松杆后回正。右扳机给油，左扳机制动。下方、左方、上方的面键分别为手刹、智驾、换视角。十字键上切换智驾模式，下隐藏或恢复界面。菜单键暂停。车库里按 Enter 或确认键会优先选择当前聚焦的按钮。

**Gamepad**　Steer with the left stick and release to center. Use the right trigger for throttle and the left for braking. The bottom, left and top face buttons control the handbrake, assisted driving and camera respectively. D-pad up changes AI mode, down toggles the overlay. Menu pauses. In the garage, Enter or confirm activates the focused button first.

**智能驾驶时踩刹车**会立即接管。按住 **S** 可刹停并保持静止，松开再按才会倒车。

**Braking takes over from either AI mode.** Hold **S** to stop and stay still, then release and press it again to reverse.

### 练一个弯 · Practice a corner

1. 在入弯前留一段加速距离，按 **Esc → 收藏这里**。想再试一次，选「回到收藏」。也可以在车库选「收藏起点」，换辆车再出发。只保存一个位置，暂停时可替换，回车库可取消。
2. 手动漂移时，右下角的**完美度**按角度、路线、回正和保速实时打分，满分 100。缓弯不用大甩尾。收稳后显示提示，暂停可看上一次和本次驾驶最佳。累计积分另算，有效侧滑满 0.70 秒才起分。智能驾驶不参与评分。

1. Leave room to accelerate before the bend. Press **Esc** and choose **收藏这里** (Save this spot). Use **回到收藏** to try again, or choose **收藏起点** in the garage to practice with another car. You can replace the single saved spot while paused or remove it in the garage.
2. During a manual drift, the lower-right dial rates angle control, road position, exit alignment and speed retention out of 100. A gentle bend rewards a smaller angle. Pause to compare your last drift with your best this drive. Cumulative points start at 0.70 seconds of sustained slip. AI drifts earn neither ratings nor points.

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
