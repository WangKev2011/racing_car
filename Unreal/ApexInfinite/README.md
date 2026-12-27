# 无尽驾驶 · 虚幻引擎版

本工程使用 Unreal Engine 5.9。这台电脑的桌面「无尽驾驶 UE5」通过 `output/DrivingLauncher.exe` 启动已打包的 Win64 独立版。开发时打开 ApexInfinite.uproject，在默认 Entry 关卡按「播放」。内容浏览器中的 /Game/Maps/Garage 是独立的 Bugatti Divo 造型查看关卡。

### 启动与光追缓存

正常游玩直接使用桌面快捷方式。首次启用完整光追、更新显卡驱动或改动材质后，驱动可能需要在本机重新生成管线。保留 NVIDIA 驱动缓存和工程使用的 D 盘 Zen 缓存。独立版不再启动编辑器。重复点击会优先定位已经打开的游戏窗口。桌面入口以工程文件夹为 `-UserDir`，设置保存在 `Saved/Config/Windows`，与编辑器的 `WindowsEditor` 配置分开。车辆调校继续使用原有用户目录。

若想在换驱动后提前完成编译，可在工程根目录用 PowerShell 运行一次 `node Unreal/ApexInfinite/Tools/warm-driving-shaders.mjs`。脚本优先使用 `output/Win64/Windows` 中的独立版，找不到时或指定 `--editor` 时使用 UnrealEditor.exe，在独立的测试目录读取当前画质副本，依次渲染八车视角与四区路线。完成后删除本次临时截图和测试存档，报告写入 `Saved/Logs/DrivingShaderWarmup.log`。加 `--garage-only` 可仅测试首屏。加 `--save-cockpits qa/cockpits` 可在巡游时保存八车高速座舱截图。引擎和缓存位置不同的电脑可指定 `--engine-root` 与 `--cache`。

### 更新桌面独立版

修改源码或素材后需重新打包。关闭游戏，在仓库根目录运行以下 PowerShell 命令。保留桌面启动器和已有设置，只更新 `output/Win64` 内的游戏。开发时仍可直接在编辑器运行新代码。

```powershell
$engine = Join-Path $env:USERPROFILE 'Epic Games/UE_5.9/Engine'
$project = (Resolve-Path 'Unreal/ApexInfinite/ApexInfinite.uproject').Path
$out = Join-Path $PWD 'output/Win64'
& "$engine/Build/BatchFiles/RunUAT.bat" BuildCookRun "-project=$project" -noP4 -utf8output -platform=Win64 -clientconfig=Development -build -cook -map=/Engine/Maps/Entry -stage -pak -iostore -NoDebugInfo "-stagingdirectory=$out" -unattended
```

如需在另一台电脑重建启动器，按 `Tools/DrivingLauncher.cs` 文件头的命令编译。启动器的第一个参数为 `output/Win64/Windows/ApexInfinite/Binaries/Win64/ApexInfinite.exe` 的绝对路径，后续参数传给游戏。也可直接双击 `output/Win64/Windows/ApexInfinite.exe`，此时游戏使用默认的独立版配置目录。

### 操作

| 输入 | 功能 |
| --- | --- |
| W / S | 向前加速 / 刹车，手动驾驶时停稳后继续按 S 倒车 |
| A / D | 向左 / 向右转。默认松手回正 14%，可在驾驶调校中调整 |
| A+D | 手动摆直前轮，保持当前行驶航向 |
| Space / Shift | 后轮手刹 / 高速油门（可单独按住） |
| F / R | 按一次 F 进入巡航，再按一次或踩刹车接管 / R 回到路面 |
| G | 智驾中切换巡航与高速漂移。按着脚刹或手刹时无法开启巡航 |
| H | 隐藏或恢复驾驶界面。上路后可按 F、H 轻松观景，按 C 换视角。保留座舱实体仪表，接管或返回车库时恢复界面 |
| 鼠标左键 | 点击仪表上的 AI 切换绿色巡航与橙色高速漂移。座舱可点仪表上的 AI 字样或右下角按钮 |
| C / Tab | 依次切换追尾、座舱、引擎盖、外侧跟拍视角 / 车库下一辆，Shift+Tab 上一辆 |
| Esc | 暂停，用鼠标选择继续驾驶、切换路段或返回车库 |
| M | 静音或恢复声音 |

手柄左摇杆松开后回正，键盘保留原来的松手回正调校。左面键切换智驾，上面键换视角，十字键上切智驾模式、下开关驾驶界面。菜单键暂停，返回键逐层退出。车库内已聚焦的按钮优先响应 Enter 和手柄确认键。旧设置已占用 G 或 H 时优先保留原绑定，可到「设置 → 控制」给新功能另选键。

## 选择路段

在车库右上角「出发地」点 **雪路**，镜头会移到车尾，朝前方的雪山取景。拖动鼠标可环绕看车，双击恢复展示角度。点击「直接上路」或按 Shift+Enter 即可从选定位置出发，保留当前调校。驾驶中也可以按 **Esc**，在「切换路段并继续驾驶」下点选大区，车辆会在对应位置停稳并立即恢复驾驶。

想重复练弯，可在弯前按 **Esc → 收藏这里**。这个位置保存在本机设置，支持跨圈、换车和重启。点击「回到收藏」会在该处路面中央静止起步，保留行驶里程。暂停时「替换收藏」会覆盖旧位置。车库的「收藏起点」可先预览，再按 Shift+Enter 出发。点「取消收藏」可移除。

手动漂移时看右下角的 **完美度**。浅弧和发卡弯按不同角度评价，分数还取决于车是否留在路面、出弯时的行进方向和保速。短漂也有评级，重撞中断记 0。收稳后显示 2.8 秒结果和练习建议。达到 95 分或刷新纪录时会亮起金色刻度和火花。暂停可看上次和本次最佳，返回车库重置成绩。观景模式隐藏提示。

| 大区 | 环线里程 | 菜单出发点 |
| --- | --- | --- |
| 秋名山 | 0–2.60 km | 0.00 km |
| 雪路 | 2.60–4.70 km | 2.85 km |
| 沙漠 | 4.70–6.80 km | 5.24 km |
| 雾泽雨林 | 6.80–9.00 km | 6.98 km |

气候随里程自动变化。秋名山路段参考日本山路风貌，沿路两侧种有樱花，未直接使用榛名山 STL。雾泽雨林的平坦泥路两侧不设护栏。四轮经过水洼时会各自溅起水花，后轮会在泥地上留下两道轮印。重置车辆或驶出雨林会清除泥印。

秋名山、雪路和沙漠的路面宽 **11.6 米**，雨林土路宽 **8.8 米**，出入雨林时平滑过渡。八款车共用同一路宽。铺装外的路肩可以行驶，车轮驶过草丛会压弯草叶。主要建筑按占地范围参与碰撞。详见[四区指南与素材出处](../../docs/four-regions.md)。

## 调校和改装

选车后按 Enter 或点「出发前调校」可调整车辆。滑轴上方的标记是推荐值，滑轴两端标出范围和效果说明，右侧数值框可直接点击输入。驱动扭矩、制动力和转向响应默认都是原厂的 100%，松手回正量默认 14%。回正量调到 0% 会保留转角，调到 100% 会在松手后逐渐摆正。驾驶途中按 Esc，可以在暂停菜单旁继续调整。

车库里的「改装」可以调整三个 RGB 通道，并在引擎盖画板上自由涂鸦。画板上方朝车头。每辆车有五个独立槽位，保存内容包括车漆、笔画和四项调校。选择空槽可将当前方案另存。「恢复出厂设置」同时恢复原厂车漆、清空涂鸦并还原推荐参数。

退出改装时，选择「保存」会写入当前槽位，「放弃」会撤销上次保存后的修改，「取消」会回到编辑器。存档归当前 Windows 用户所有，重启后会载入每辆车上次保存的槽位。

巡航或高速漂移中踩刹车接管后，按住 S 会刹停并保持静止，松开再按才会倒车。按住刹车不能开启巡航。

直线按住空格，后轮手刹约 0.37 秒逐步咬合。过连续弯时，按住 W 和空格，再交替按 A、D，车尾会连续换向。高速入急弯时，沿弯道内侧持续转向能收紧路线。松开空格即可收尾。倒车时车外视角的仪表显示 R，按 W 会先停稳再向前开。手柄使用左摇杆转向、右扳机给油、左扳机制动及倒车、下方脸键拉手刹。

雪路有覆雪山坡和霜色路肩。驾驶场景使用 UE 太阳光、天光、大气与距离雾。车库和暂停菜单中的「设置」可调整画面、音频和控制。「音频」可分别调节总音量、引擎与排气、轮胎、风声、砂石路噪。「控制」可更换驾驶及菜单的主键并恢复默认。设置会保存在本机。

入弯时轻点手刹可以短暂摆尾。四个区域都适用以下操作。

- **hw（缓弯）** 入弯时保持 W 给油，按住空格并朝弯内转向。车头逐渐指向弯心，车尾沿弯外侧滑。临近出口时同时松开方向和手刹，保持油门即可回正。
- **jw（急弯）** 从内线或外线入弯，持续朝弯内打方向以收紧弧线，出弯时松开手刹。保留 90°、120° 和 180° 的漂移路线及出弯回正辅助。

挡风玻璃上的车速和弯道提示始终在方向盘上方。车外视角看屏幕上方中央的弯道提示，青色表示缓弯，琥珀色表示急弯，橙红色表示发卡弯。手动漂移时可看侧滑角和有效时长。满 0.70 秒显示预计积分，出弯收稳后显示本次得分和总分。急弯和发卡弯在导航中按车速提前约 3 秒高亮，最少提前 60 米。按住 W 普通加速，按住 Shift 快速加速；松开 Shift 后，仍按 W 会恢复普通油门，两键都松开则滑行。擦撞护栏时仍可沿栏滑动，正面撞击会损失更多速度。

## 画面与光追

在「设置」→「画面」中，画质预设可选「均衡」「高画质」「极致」。独立游戏首次启动使用「高画质」，与手动选择同档使用相同的画质分组和渲染比例。已有自定义分组会保留，界面显示「自定义」。车库和驾驶视角共用「硬件光追」设置。兼容设备首次启动时默认选择「完整」并开启「动态阴影」。

| 硬件光追 | 反射与间接光照 | 开启「动态阴影」时的太阳阴影 |
| --- | --- | --- |
| 关闭 | 屏幕空间反射和天空环境光 | 阴影贴图 |
| 仅反射 | Lumen 硬件光追反射，车漆能映出屏幕外的景物，保留天空环境光 | 阴影贴图 |
| 完整 | 在光追反射基础上增加 Lumen 间接光照 | 支持时使用光追软阴影，否则使用阴影贴图 |

「动态阴影」可单独关闭，反射和间接光照仍按所选模式运行。设备或当前图形模式不支持硬件光追时，游戏会禁用光追选项并使用屏幕空间反射，保留原有光追偏好。旧版光追反射开启的存档会沿用「仅反射」，已关闭的仍为「关闭」。手动选择「完整」后会保存新的选择。

三档切换已通过 `ApexInfinite.UI` 验证。分别关闭硬件光追和动态阴影后，`ApexInfinite.SettingsReload` 确认重启后两项仍为关闭。记录见仓库根目录下的 `qa/light-ux.log` 和 `qa/light-ux-reload.log`。

下表为 `ApexInfinite.Capture` 山路帧时间。前三行均使用 RTX 5060 Ti、DX12、1600×900 输出、引擎画质分组 3 和相同的渲染比例，动态阴影开启。最后一行为新用户的默认高画质。山路测试只代表这台机器上该路段的帧时间。

| 运行方式 | 中位数 | 第 95 百分位 | 日志 |
| --- | ---: | ---: | --- |
| 更新前 | 3.3 ms | 4.0 ms | `qa/light-before.log` |
| 完整光追 | 7.7 ms | 9.3 ms | `qa/light-matched.log` |
| 以 `-noraytracing` 启动，使用屏幕空间反射和虚拟阴影贴图 | 5.3 ms | 6.7 ms | `qa/light-matched-off.log` |
| 默认高画质，完整光追 | 7.1 ms | 8.8 ms | `qa/light-finish.log` |

## 车型

车库有两排共八台车。第一排为 Bugatti Divo、Lamborghini V12 Vision Gran Turismo、Mercedes-AMG GT3、Porsche 911 Carrera 4S，第二排为 Lamborghini Aventador Roadster、McLaren 600LT、Ferrari LaFerrari、Pagani Utopia。前四车存档键不变，每台车使用各自的五个方案槽。车辆顺序见 `Tools/vehicle_ids.json`，与 C++ 的 `ApexTune::CarKey` 一致。

已经导入的车辆可直接在 UE 运行。重建离线模型工具的依赖时，在 `Unreal/ApexInfinite` 执行 `npm ci`，其中 three 供环境模型生成脚本使用，meshoptimizer 供车辆减面使用。游戏运行无需 Node.js。

车辆输入为 `SourceArt/Models/vehicles/<id>.glb`（米制、+Y 向上、-Z 车头、+X 右侧，地面 y=0，带 `Wheel_FL/FR/RL/RR` 轮心枢轴与 `BodyPaint` 车漆材质及原始 PBR 贴图）。桌面管线分三步：先在仓库根目录运行 `node Unreal/ApexInfinite/Tools/prepare_replacement_cars.mjs`，把素材旋转到 UE 工程约定的车头 +X 朝前并生成 `Intermediate/ReplacementCars/<id>_rig.glb`（含 `Body`、四个以轮心为中心的车轮、可选转向盘/卡钳与整车 `SM_<id>` 网格）、`ApexPartOffsets.inl` 和 `ApexReplacementHoods.inl`；再在 UE 中运行 `Content/Python/import_replacement_cars.py` 导入 `/Game/Cars/Rig/<id>/<Part>`、`/Game/Cars/Blender/SM_<id>_shell` 与 `/Game/Cars/<id>/SM_<id>`；最后运行 `Content/Python/build_car_materials.py` 生成 `/Game/Cars/Materials` 母材质并把各车 `BodyPaint` 挂到清漆车漆母材质（保留供给车漆贴图/底色），其余供给 PBR 材质和嵌入贴图原样保留。`Content/Python/cleanup_legacy_cars.py` 用于删除旧六车 `/Game/Cars` 资产并同步 Garage 查看关卡。Garage 的建筑反射来自 [Poly Haven · Modern Buildings 2](https://polyhaven.com/a/modern_buildings_2)。

## 当前实现

八台车均使用提供的网格与材质。车身使用按车漆折线细化的近景壳 `SM_<id>_shell`，车轮按供给轮心旋转与前轮转向，AMG GT3 保留独立转向盘与前轮卡钳，保时捷保留独立卡钳。四台新增车辆均保留原车内饰、可转动的方向盘和独立卡钳。玻璃、灯组、牌照、碳纤维和内饰使用供给的 PBR 贴图与材质参数，未用通用材质覆盖。车漆可在改装页调整 RGB 与亮面/磨砂质感。`M_ApexCarPaint` 支持乘算供给车漆贴图（例如 AMG GT3 的涂装）以保留原始外观。

进入游戏后可以在车库选择车型、车漆和画质。按 C 切换到座舱，仪表显示车速、转速、挡位和换挡灯。前挡风玻璃上的半透明导航显示车头箭头、前方路线、下一弯方向和距离，以及当前大区和本圈里程。车外视角保留左上角路线图和右下角驾驶仪表。车辆自动换挡。车轮、方向盘和排气等部件使用独立网格。声浪由 UE 音频混音器实时合成。

公路每 9 公里循环一次，四区分界与过渡权重由 `Source/ApexInfinite/ApexRegions.h` 按道路中心线里程计算。远处的摄影全景与地形网格叠合，近处的树、草和路标使用实例化网格。驾驶时按 200 米分块补加载前方路段。

第一段盘山路从约 1.03 公里开始，依次有 90°、120° 大弯和 180° 发卡弯。导航按道路中心线里程计算到下一弯的距离。

追尾镜头沿滑行方向跟拍，入弯时能看到车头转向弯心。按错方向、超速入弯或驶上路肩时仍可能冲出路线。

沿途十二类独立模型（含新建的护栏立柱与分层贴图植被）集中在 `SourceArt/Blender/Roadside.blend`。同目录的 `build_scenery.py` 可在 Blender 后台重新生成模型，`Content/Python/import_blender_scenery.py` 将它们导入 UE 并生成三档 LOD。道路、贴合道路的地形及湖面由 UE 分块生成。

在 Blender 内修改并保存模型后，从 `SourceArt/Blender` 运行 `blender -b Roadside.blend -P build_scenery.py -- --export-edits` 导出修改，再执行 UE 导入脚本。重新运行整库生成会重建源文件。

近景材质与贴图由 `SourceArt/World/generate_world_textures.py`（镀锌护栏、路牌图集、沥青/地形法线与岩石贴图）和 `SourceArt/Foliage/generate_foliage_art.mjs`（叶簇、针叶、草丛图集与网格）在仓库内生成，再由 `Content/Python/build_world_assets.py` 和 `build_foliage_assets.py` 导入 `/Game/World`。其中派生法线来自仓库已有 CC0 贴图。教区教堂由 `SourceArt/Blender/build_chapel.py` 生成 `SourceArt/Chapel/SM_ApexChapel.glb`，贴图由 `SourceArt/Chapel/generate_chapel_textures.py` 程序化生成，再由 `Content/Python/build_chapel_assets.py` 导入为 `/Game/World/Chapel/Meshes/SM_ApexChapel`（三档 LOD、12 个材质槽）。

原生车辆的活动部件来自 `Tools/prepare_replacement_cars.mjs` 生成的 `/Game/Cars/Rig/<id>` 资产与 `ApexPartOffsets.inl`。修改供给车辆 GLB 后，需重新运行该工具、`import_replacement_cars.py` 与 `build_car_materials.py`，再重新编译并验证。

沿途有茶屋、鸟居、神社、发卡弯设施和绿洲等地标。地标网格与牌面由 `SourceArt/Blender/build_landmarks.py` 和 `SourceArt/Landmarks/generate_landmark_textures.py` 生成，再由 `Content/Python/build_landmarks_assets.py` 导入 `/Game/World/Landmarks`，含三档 LOD。`ApexInfinite.WorldTour` 用于检查地标、净空与跨圈位置。

车用材质与近景外观由仓库内脚本统一生成：`SourceArt/Cars/generate_car_textures.mjs` 程序化生成碳纤维与金属漆片贴图，`Content/Python/build_car_materials.py` 建立 `/Game/Cars/Materials` 下的车漆（清漆，可乘算供给涂装贴图）、碳纤维、玻璃、灯组、标准 PBR 与接地阴影母材质，并只把各车 `BodyPaint` 重新挂接；其余供给材质与贴图保持导入状态。改装页的「漆面质感」在 0–100% 间调节车漆清漆/磨砂程度，随每辆车的五个方案槽位保存；存档按稳定车型 id（`car-divo-*.tune`、`car-legacy-*.tune`、`car-amggt3-*.tune`、`car-carrera4s-*.tune`）读写，存档格式仍兼容读取 v1/v2 记录。旧六车按数字索引保存的 `car-0..5-*.tune` 文件不会被新四车读取或选中，但仍原样保留在本地存档目录中。

自然景物层 `/Game/World/Natural` 由 `Content/Python/build_natural_assets.py` 与 `SourceArt/Natural/*` 构建。地表混合草地、林下、岩壁、沙地、雪和砾石六层，权重由 `ApexRoad.cpp` 写入顶点 UV1–UV3。天空、地表和植被色调随大区变化。自然景物所用的 Poly Haven 与 ambientCG 贴图、HDRI 和模型采用 CC0，作者与链接见 [Natural/CREDITS.md](SourceArt/Natural/CREDITS.md)。原版自然景物制作记录见 `qa/realism-report.md`。

四区补充素材由 `SourceArt/Blender/build_regions.py` 处理，再由 `Content/Python/import_regions.py` 导入 `/Game/World/Regions`。路面材质 `M_ApexRegionalTrack` 根据 UV1 混合沥青、雪和泥地。雨林使用花烛、竹芋与盘根，秋名山和沙漠分别使用岩坡与碎岩。

远景雪山采用 Nate Loper 的 [Mount Fuji Volcano Wide Area Model - Japan](https://sketchfab.com/3d-models/mount-fuji-volcano-wide-area-model-japan-2bc48894d5c0496eb83d7b0eaf529499) 和 perryfactor6177258 的 [Snow Mountain Pack 01](https://sketchfab.com/3d-models/snow-mountain-pack-01-8860df71b32e47eaa20d239b91aad940)，均采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。`Content/Python/import_snow_peaks.py` 以峰顶为中心重定位顶点，拔高地形，缓降地块边缘，再为远景重新着色并加雾。三个网格导入 `/Game/World/SnowPeaks` 后由 `ApexSnowPeaks.cpp` 摆放。

四区改造前的第二轮写实精修记录（`qa/realism-polish-report.md`）：绿洲棕榈改为 30 余片多层羽状叶 + 照片树皮的原创日期棕榈，绿洲池改为不规则砂岩池（砾石滩/卵石/巨石/芦苇/睡莲）；岩拱与台地重建为带侵蚀沟槽、盖岩、石柱与坡脚崩积物的自然形体并保持 3 档 LOD；树木改用 `SourceArt/Natural/trees.mjs` 生成的更饱满原创骨架（阔叶 A/B、樱花 A、针叶 A/B，3 档 LOD）与更密照片叶簇图集，林缘与路肩新增蕨/灌木/高草/野花/湖岸芦苇带，地表材质新增落叶/腐殖照片层（顶点色 alpha）与风纹/岩层/宏观变化；湖水与绿洲池改为深青绿菲涅尔反光水面与多频涟漪法线。1600×900 两次 `ApexInfinite.Capture` 中位 4.5 ms / p95 5.7 ms；全部桌面自动化测试通过。新增外部素材仅 Poly Haven CC0 `palm_bark`/`palm_tree_bark`，来源见 `SourceArt/Natural/CREDITS.md`。
