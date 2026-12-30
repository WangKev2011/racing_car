# 无尽驾驶更新记录

## 2026-12-30 · 回退至高速智能驾驶与漂移回正版本并保留漂移实时完美度打分

- 按需求将游戏玩法、界面、镜头、道路和操控整体回退到 2026-12-27「高速智能驾驶和漂移回正」基线，只保留**漂移实时完美度打分与动效**（百分制实时刻度弧、脉冲结算、95 分/新纪录金色火花、预计积分与出弯建议），以及 `AGENTS.md` 和 `.gitignore` 工程规范。
- 已撤销的内容：PR #3 的收藏练习点、暂停页个人最佳对照；PR #2 的 H 键观景模式、G 键切高速漂移、手柄松杆归中/焦点/路肩砂石声渐入及秋名山路牌/草丛调整；PR #1 后半段的车库「直接上路」(`Shift+Enter`)、车库 Tab 换车、追车镜头抬升与弯道前瞻、屏幕上方弯道分色预告、座舱玻璃车速投影、雪路对比度调整、刹车接管与 jw 弯心松手回正、高速 AI 3.05 m 走线余量（恢复为 2.70 m）及车库换车首帧补丁。
- 恢复图 1 界面布局：左上角独立小地图与 `TOTAL 总里程` 面板，右下角仪表内嵌绿色 `巡航` / 橙色 `高速漂移` 可点击 AI 按钮，座舱保留挡风玻璃简洁弯道指引与右下角 AI 按钮。手动漂移时在车速表上方实时显示完美度刻度弧与动效。
- UE 5.9 编辑器目标（`ApexInfiniteEditor Win64 Development`）与桌面独立版（`ApexInfinite Win64 Development`）均已重新编译并更新到桌面快捷方式指向的程序。
- 1600×900 高画质、完整光追离屏回归通过：`ApexInfinite.Drive`、`ApexInfinite.DriftRating`、`ApexInfinite.Handling.Skidpad50m`、`ApexInfinite.SportPilot`、`ApexInfinite.SportFleet`、`ApexInfinite.UI`、`ApexInfinite.Capture` 共 7 项，编辑器与独立版全部通过。山路段帧时间：编辑器 1,762 帧中位数 5.6 ms / P95 6.5 ms（`qa/revert-pilot-rating-editor2.log`）；独立版 1,095 帧中位数 8.8 ms / P95 9.6 ms（`qa/revert-pilot-rating-standalone.log`）。未做真人实体手柄或全屏切换测试。详见[回退与验收记录](docs/optimization-2026-12-30.md)。

## 2026-12-28 · 漂移完美度和练习点

- 旧版按有效侧滑时间累计积分，短漂没有结果，长漂也看不出出弯质量。新增实时百分制完美度，随角度、路面位置、回正和保速变化。出弯显示建议和脉冲动效，达到 95 分或刷新本次最佳时亮起金色刻度与火花。暂停页可对照上次和最佳，返回车库清零。原有积分和操控保持不变。
- 练同一处弯道时，按 Esc 可收藏当前位置，支持从暂停页直接返回或在车库换车后从收藏点出发。只记一个位置，覆盖和取消均需手动操作。
- 1080p 离屏测试通过，编辑器游戏模式 6 项、桌面独立版 11 项，独立版生成 32 张 1080p 截图。同机高画质完整光追山路段中位数 8.2 ms，P95 9.3 ms。未单测动效耗时或真人手柄体验。Divo 大舵角时方向盘仍会遮挡部分实体仪表，可看挡风玻璃上的车速。详见[评分规则与实测](docs/optimization-2026-12-28.md#续篇--收藏练习点与实时漂移完美度)。

## 2026-12-28 · 轻松兜风、摇杆归中与山路指引

- 观景时按 H 隐藏地图、HUD 和鼠标，保留座舱实体仪表。再按 H 或接管即可恢复。按 F 巡航后可用 G 切换高速漂移。旧改键冲突时优先保留玩家设置。
- 修正手柄松开摇杆仍持续转弯、拉着手刹能重新进入巡航、聚焦车库按钮却误入调校的问题。补手柄暂停、返回、换视角和智驾操作。车库快捷键放到对应按钮旁，漂移进度条提示 0.7 秒起分。压到路肩时砂石声逐渐出现。
- 秋名山 2.06 km 的反向路牌改为弯前右箭头，减少山脊上方悬空的草团。均衡画质保留用户光追选择，补充卡顿时的设置提示。
- 编辑器游戏模式 4 项通过。Win64 独立版在 900p 和 1080p 各通过 10 项，1080p 高画质完整光追山路 1,160 帧，中位数 8.2 ms，P95 9.5 ms。手柄与音效使用模拟输入及合成数据，未做真人手柄和听感测试。详见[五轮评审、取舍和测试记录](docs/optimization-2026-12-28.md)。

## 2026-12-27 · 车库换车首帧与交付规范

- 修复车库切换到 Lamborghini V12 Vision Gran Turismo 时首帧可能只见卡钳的问题。仅玩家车身和独立部件使用一致的渲染策略，保留材质管线预热，避免车壳与车轮分批出现。首次绘制仍可能等待编译，光追反射短时有噪点。
- 新增帮助悬停、换车首帧与稳定帧三张独立截图，分别核验。编辑器游戏模式通过 UI、Drive、Handling.Skidpad50m。桌面独立版再次通过这三项和 Capture、SportPilot、SportFleet、TurnPreview。山路同条件 1,207 帧中位数 / P95 为 7.9 / 9.0 ms。本地日志为 `qa/ridge-review-shipped.log`。
- 在 AGENTS.md 明确分轮记录、验证和 GitHub 提交要求。在 .gitignore 补充构建、缓存、压缩包和本地源素材规则，保留运行资产、脚本及署名。

## 2026-12-27 · 体验评审、快速上路与弯道视野

- 车库点「直接上路」或按 Shift+Enter，沿用选好的车、出发地和调校。点「出发前调校」或按 Enter 仍可先调车。修复车库 Tab 键换车，Shift+Tab 可回到上一辆，支持改键。帮助提示避开出发地，改装页标明原厂色和待保存的空槽，涂鸦工具栏为撤销、清空留足空间。
- 追车镜头随车速和坡顶抬升，略朝前方弯道偏转。上方中央按弯型区分青色缓弯、琥珀色急弯、橙红色发卡弯。急弯和发卡弯按车速提前约 3 秒高亮，至少提前 60 米。座舱保留原仪表，挡风玻璃同步显示车速、弯型和距离。雪路加深行车带、增强黄色中线和地图对比度，分开显示环线位置与实际行驶里程。
- 手动漂移时显示有效时间、角度和预计分，持续 0.70 秒后可得分，收稳后显示本次得分和总分。jw 弯心后同时松开方向和手刹，行驶方向逐步跟随出口，保留内外线，再打方向可立即接管。左右各三种松手时机从六次触栏降为零次。
- 踩刹车可接管巡航或高速漂移。按住 S 能刹停，松开再按才倒车。追车仪表将挡位与 AI 按钮分开显示。高速 AI 调整内外线，给横摆中的车身多留空间。
- UE 5.9 的 ApexInfiniteEditor 和 Win64 Development 独立版均构建成功。桌面版通过 Drive、Handling.Skidpad50m、SportPilot、SportFleet、TurnPreview、UI 和 Capture。八辆原厂车各跑 9,150 米，保守估算的最小车身余量从 30.4 增至 64.0 厘米。Divo 的 9 公里均速保持 163.7 km/h，峰值 265.2 km/h。
- 同机桌面版 1600×900 高画质、完整光追，山路帧时间中位数和 P95 由 7.9 / 9.0 ms（1,206 帧）变为 8.0 / 9.1 ms（1,186 帧）。依据本地 `qa/ridge-review-before.log`、`qa/ridge-review-installed.log`。[本轮评审与复测记录](docs/optimization-2026-12-27.md) 保留实测依据和限制。

## 2026-12-27 · 高速智能驾驶和漂移回正

- 按一次 F 进入普通巡航。点击仪表的绿色 AI 按钮切换橙色「高速漂移」，再点回到巡航。座舱里也可以直接点仪表屏上的 AI。按 F 或拉手刹接管，再开智能驾驶默认回到巡航。自动漂移不计入玩家得分。
- 高速档每 5 米采样一次整圈路线，结合路宽和连续弯优化行车线，按车型极速、扭矩、制动距离和前方曲率提前控制油门与刹车。四个区域都能自动漂移，雨林弯道降低目标速度。极低制动力调校下高速档仍保留辅助减速。
- hw 手动漂移回正角速度上限由 28 降至 22°/秒，降低角加速度。jw 出弯仍先纠正行驶方向，车头按入弯速度用 0.75 至 0.92 秒逐步回正，原来为 0.64 秒。弯中切换巡航、按 F 接管或同时打方向拉手刹时，保留当前侧滑角连续过渡。
- UE 5.9 编辑器游戏模式通过 Drive、Handling.Skidpad50m、NewCars.Drive、SportPilot、SportFleet、UI（含车间操作）和 Capture。同机 1600×900 高画质完整光追下，山路帧时间中位数 / P95 从 6.1 / 7.4 ms（1,602 帧）到 5.8 / 6.8 ms（1,705 帧），两次单次采样见 `qa/ridge-pilot-base.log` 和 `qa/ridge-pilot-final.log`。
- 桌面快捷方式对应的独立版通过 Drive、Handling.Skidpad50m、SportPilot 和 SportFleet。八辆原厂车均完成 9,150 米且无护栏碰撞，另测两种极端制动配置和一圈切换 30 次。Divo 跑完 9 公里均速 163.7 km/h、峰值 265.2 km/h、最大侧滑角 32°。由 20.4° 侧滑切回巡航，0.86 秒降至 2° 以下。引擎按键和 HUD 点击测试覆盖追车与座舱，见 `qa/ridge-pilot-installed.log`、`qa/ridge-pilot-installed-shots/`。

## 2026-12-27 · 秋名山环山公路

- 秋名山保留原路宽和 2.60 公里长度。路线绕同一座不规则山体约 323°，从山脚沿西坡持续爬升 96.5 米，在 1.28 公里处翻过山口，经东侧两个 180° 折返弯下到湖边，随后接回雪路。保留两段 52° 缓弯，最大纵坡 11.42%。
- 外侧弯道增设护栏，沿山脊留出眺望雪山和湖面的视野。整平教堂院落，将休息区移到 1.44 公里处的山肩，接顺折返之间的坡面。追车镜头减小俯仰跟随，收油滑行时坡度会影响车速。从 72 km/h 收油一秒，上坡和下坡的实测车速分别为 64.55 和 71.37 km/h。
- UE 5.9 编辑器游戏模式与桌面独立版均通过 Drive、Handling.Skidpad50m、NewCars.Drive、RoadJoin、StructureCollision、Roadside、MicroProps 和 WorldTour。八辆车分别自动驾驶 9,150 米，最大横向误差 35.7 厘米。记录见 `qa/ridge-massif-e.log`、`qa/ridge-massif-installed.log`，路线及实机图见 `qa/akina-pass.png`。
- 同机 1600×900 高画质完整光追，编辑器游戏模式 Capture 的山路帧时间中位数 / P95，本次改动前为 25.9 / 37.2 ms（375 帧），改动后为 5.6 / 6.5 ms（1,740 帧）。本次基线明显慢于同一旧版上轮的 6.1 / 7.4 ms，不据此推算性能增益。保留 `qa/ridge-massif-before.log` 和 `qa/ridge-trail-isolated.log` 供对比。

## 2026-12-27 · 雨林多余路面修复与漂移胎烟

- 桌面独立版的 9 公里接缝曾把一排顶点拉回上一圈起点，导致黄线柏油路穿过雨林和泥路。采样时保留与圈次位移匹配的终点，原路线、路宽和折返弯不变。增加 RoadJoin 检查和 WorldTour 的 `-ApexForestSurvey` 俯拍模式，覆盖 6.70 至 9.10 公里。
- 铺装路漂移时，两只后轮按车速、打滑强度和持续时间产生连续烟带，贴地扩散后向上翻卷。靠近追车镜头时淡出。保留雪粉、泥水和路肩扬尘的独立效果。独立版相同侧滑输入下，0.4 秒和 2.8 秒分别为 36 和 175 个活跃烟团，持续漂移时可见烟团中心横跨 3.88 米，恢复抓地后 2.25 秒内消散。
- 独立版复现记录见 `qa/ridge-joint-stock.log`、`qa/ridge-joint-repro.log`。修复后桌面启动程序通过 RoadJoin、Drive、Handling.Skidpad50m、MudTrail、WorldTour 和 Capture。69 处正负圈次接缝的最大多余间距由约 5.65 公里降至 0.001145 厘米，已检查 13 张俯拍。见 `qa/ridge-trail-installed.log`、`qa/rainforest-drift-compare.png`。
- UE 5.9 编辑器游戏模式通过 RoadJoin、Drive、Handling.Skidpad50m、MudTrail 和 Capture。同机 1600×900 高画质完整光追，山路帧时间中位数 / P95 改动前为 6.1 / 7.5 ms（1,610 帧），改动后为 6.1 / 7.4 ms（独立复测 1,612 帧），同机并行编译时另测得 6.4 / 7.8 ms（1,537 帧）。详见 `qa/ridge-trail-before.log`、`qa/ridge-trail-b.log` 和 `qa/ridge-trail-isolated.log`。

## 2026-12-27 · hw 横滑、雨林轮胎排水与兰博基尼第三视角

- 四个区域的 hw（缓弯）延长带油横滑，按车速和后轮负荷调节摆尾与恢复速度。限制车头转向速度和角加速度，短弯松开方向和手刹后更早收稳。保留 jw（急弯）原路线和出弯回正。参考 [Project Chrono 的轮胎模型说明](https://api.projectchrono.org/wheeled_tire.html)，沿用本项目的驾驶模型。
- 110 km/h 入秋名山 52° 长 hw，左右两侧弯中平均侧滑角由 3.70° 提至 13.79°，车身横向速度由 1.96 提至 7.23 m/s。最低车速 108.5 km/h，峰值偏离路中 0.97 米。左右 17° 短弯出弯侧滑角均在 1° 内。新增按逐帧位移测量的横滑、速度与过渡检查，更新了与新手感冲突的旧角度范围。
- 雨林积水按各轮接触位置、水深与轮速向两侧排开，胎面带起的水珠和近地水雾独立运动，去掉整片弧形水幕和落地亮斑。离开积水后停止喷射。新增过水、追尾视角与干地消散检查。
- Lamborghini V12 Vision Gran Turismo 的引擎盖视角移出车体，保留车鼻与前方道路。补充四视角巡检，可用 `-ApexShotCar=legacy -ApexViewProbe` 单独截图。
- UE 5.9 编辑器游戏模式通过 Drive、NewCars.Drive、Handling.Skidpad50m、Vehicle.Shots、MudTrail 和 Capture。同机 1600×900 高画质、完整光追，山路帧时间中位数 / P95 为 6.1 / 7.3 ms（1,615 帧），改动前为 6.1 / 7.5 ms（1,603 帧）。日志见 `qa/ridge-wet-before.log`、`qa/ridge-wet-b.log`（旧操控使用新版检查，记录横滑基线）和 `qa/ridge-hw-final.log`。
- 本机桌面独立版已更新并复测，通过 Drive、NewCars.Drive、Handling.Skidpad50m、Vehicle.Shots 和 MudTrail。见 `qa/ridge-hw-installed.log` 和 `qa/hw-desktop.png`。

## 2026-12-27 · 秋名山环山路线与桌面快速启动

- 秋名山前段增加连续爬坡、贴山转向和交替长弯，中段保留原来的 90°、120° 和 180° 漂移弯，后段沿湖下坡。保持原路宽和 9 公里循环。弯道内侧增加石砌挡墙及碰撞，谷侧调整护栏和樱花林，沿途保留 13 处观景开口。
- 修复发卡弯外驶过另一侧路肩时车轮采到下层地形的问题。四个朝向的坡面测试最大高度误差由 27.7 厘米降至 2.8 厘米。两项长漂测试改用村前直道和起点前直道，避免新增侧坡干扰，保持原断言和车辆调校。
- 本机桌面快捷方式改为启动独立版，重复点击优先切回已有窗口。沿用原画质、键位和调校目录。预热脚本优先选择独立版。极致画质、完整光追、1600×900 离屏预热后，编辑器方式记录首帧 13.43 秒，独立版两次 5.00、5.12 秒。使用桌面快捷方式同一启动器和参数追加自动化标志测得 4.85 秒。首次独立版启动时本机驱动编译光追管线，约 47 秒才记录首帧。更新驱动后可能再次发生。
- UE 5.9 编辑器目标与 Win64 Development 独立版均编译成功。Drive、NewCars.Drive、Handling.Skidpad50m、Roadside、StructureCollision、Capture、WorldTour 通过。八车自动驾驶各完成 9,150 米。独立版另验八车驾驶、截图、挡墙碰撞、车库和配置回读。巡游对照图见 `qa/ridge-akina-preview.png`。
- 同机 1600×900、高画质、完整光追，编辑器游戏模式山路帧时间中位数 / P95 由 6.7 / 7.9 ms（1,473 帧）变为 5.7 / 6.5 ms（1,732 帧），独立版为 5.6 / 6.3 ms（1,751 帧）。这是单次观测，路线已变化。日志保留在 `qa/ridge-{base,try3,check,native,editor-warm,warm1,warm2,linktest}.log`。

## 2026-12-27 · 车库清洁与分散落花

- 车库和出发前的调校界面不再显示飘落的花瓣、雪花或车身附着物。进入驾驶后才开始飘落，换车、换区和回车库会清除上一状态。
- 从八台车的原始模型各采样 24 个车身落点，分布在前部、车顶或上侧车身、尾部。花瓣逐片降落，车身同时最多 6 片，每一区域最多 2 片，落点间隔至少 45 厘米。雪花分散为最多 15 处细雪粒。车速升高会缩短停留时间。
- UE 5.9.0 Win64 Development 编译及 Drive、Handling.Skidpad50m、Capture（-ApexWeatherProbe）通过。LaFerrari 在车库和刚进入驾驶时为零片，约 7 秒后观测到 4 片。911 雪地观测到 13 处，两车均覆盖前、中、后三处。返回车库后归零。实机截图和日志见 qa/contour-body-shots 与 qa/contour-body.log。
- 同机 1600×900、高画质、完整光追，山路 1,498 帧中位数 / P95 为 6.6 / 8.1 ms，上版为 6.3 / 7.2 ms（qa/contour-verified.log）。保留两次结果，单轮观测无法确认差异的原因。

## 2026-12-27 · 秋名山环山弯、漂移过渡和车身环境效果

- 秋名山 773–984 米新增一右一左两个 52° 长弯，半径 90 米，中间留 18 米直线。调整沿弯电杆接线及狭窄坡脊上的车身支撑，保留原路宽。
- 四个区域的高速缓弯都提前读弯，限制转向速度变化，分开处理行进方向和车尾侧滑。松开手刹后逐渐恢复抓地。90°、120° 和 180° 急弯保留原漂移路线，弯尾用约 0.64 秒向出口方向回正。反打或松手后重新打方向可以立即接管。
- 樱花瓣会落到车漆上并随气流卷走，雪路会在引擎盖上积雪，后轮带起雪粉和雪粒。雨林后轮抛出泥块、湿土和路边碎叶，过水时轮旁形成水幕、飞溅和落水涟漪。复用现有素材，沙漠未添加专属效果。
- 验证使用 UE 5.9.0 的 ApexInfiniteEditor Win64 Development。Divo 左右两个新弯均可持续漂移，75 和 110 km/h 入弯分别持续 3.68 和 2.08 秒，最大横向偏移分别为 1.30 和 1.16 米。
- 新增四区 30 组高速缓弯回归测试，覆盖 145、185、220 km/h，分别从弯头和弯前 7.5 米起漂。以秋名山首个新弯、220 km/h 提前起漂为例，按 90 Hz 采样，相邻两帧车头角速度的最大变化由 58.6 降至 2.8°/秒，最大横向偏移由 7.55 降至 0.24 米。8 组急弯在松开转向和手刹后无撞栏，测试结束时车头与道路方向差不超过 0.09°，另测反打与同向重新接管。
- Drive、NewCars.Drive、Handling.Skidpad50m、Capture、MudTrail、Roadside、StructureCollision 均通过。八车各完成 9,150 米巡航。雨林水坑测得 274 个活动水滴，累计产生 334 个。使用 -ApexContourProbe 检查两个新弯、Divo 花瓣、911 积雪及雪路与雨林漂移截图。
- 同机 1600×900、高画质、完整光追的山路帧时间中位数 / P95 为 6.3 / 7.2 ms（1563 帧，qa/contour-verified.log）。保留上版 6.3 / 7.9 ms（qa/light-classic11-perf.log）及本轮特效调整前 6.2 / 7.3 ms（qa/contour-solo.log）。

## 2026-12-26 · 恢复最初的宽路

- 秋名山、雪路、沙漠的路面总宽恢复到 11.6 米，雨林土路恢复到 8.8 米。秋名山两条白线间宽 8.3 米，中央为连续黄线。进入和离开雨林时，路面和路肩一起平滑过渡。八辆车共用同一路宽，换车不会让路面收窄。
- 雨林的泥印、溅水和路边草丛按实际路缘定位，保留现有弯道和驾驶调校。
- UE 5.9.0 Win64 Development 编辑器模块编译通过。驾驶、八车巡航、50 米定圆、压草、泥印与水花、建筑碰撞六项测试全部通过，覆盖四区路宽和两段过渡中点。Windows 共享工程包解压后 1,327 个文件逐个校验通过，内含与桌面版一致的编译模块。

## 2026-12-26 · 恢复原车道宽度并制作 UE 5.9 工程包

- 四区主路恢复到加宽前的比例。按当前车型的含镜车宽乘以 5/3，居中时两侧各留三分之一车宽。八车实测 3.38–3.93 米。保留樱花、雪山、雨林水花、可压草丛、建筑碰撞和座舱投影。
- 编译通过，驾驶、八车巡航、50 米定圆、压草、泥印与水花、路边设施、细节道具、建筑、界面和巡游十项测试均通过。1600×900 高画质完整光追下，山路 Capture 共 1,436 帧，中位数 6.8 毫秒，P95 为 8.7 毫秒。上一版加宽车道时为 6.5 和 8.2 毫秒，本次同时进行了工程归档。
- Windows 编辑器工程包包含已导入的游戏资源、源码、UE 5.9.0 编辑器模块、打开说明和素材署名。解压后 1,327 个文件均通过逐文件校验。公开源码版使用相同的游戏内容，需要在本机编译编辑器模块。

## 2026-12-26 · 四区主路加宽 50%

- 秋名山、雪路、沙漠和雾泽雨林的主路宽度由车宽的 5/3 调为 2.5 倍。八台车实测路宽 5.06–5.90 米，车身居中时左右各余 0.75 个车宽。路边线、路肩、雨林草丛和泥印范围随车宽调整，保留原有弯道和漂移参数。
- ApexInfiniteEditor Win64 Development 编译通过。驾驶、八车巡航、定圆、压草、泥印与飞溅、建筑碰撞、路边设施、细节道具、界面及巡游十项测试通过，本机加宽前后对比图见 `qa/wide15-comparison.png`。同机 1600×900 高画质完整光追 Capture 通过，山路 1,505 帧中位数 6.5 毫秒，P95 为 8.2 毫秒。之前两次分别为 6.4/7.9 与 6.4/8.0 毫秒。
- 清理 1,758 张旧测试截图、旧测试输出、备份日志和可重建的 UE 编译中间文件等，共 2,306 个文件、6.94 GiB。清理后重新启动游戏并通过 50 米定圆测试。保留可运行模块、素材、存档、参考和基准图、当前验收结果与运行缓存。下次编译将重建预编译头。本机明细见 `qa/wide15-cleanup.csv`。

## 2026-12-26 · 挡风玻璃导航、单车宽山路与雾泽雨林

- 按 C 进入座舱，前挡风玻璃右侧显示半透明路线、车头箭头、弯向和距离。保留实体仪表，车外继续使用左上角地图。座舱采用屏幕空间透视投影，不依赖车窗网格。
- 四区主路随车型切换，路宽为含后视镜车宽的 5/3。实测八车路宽 3.38–3.93 米，居中时两边各留三分之一车宽。越线有砂石反馈，压到路肩仍能漂移。主要建筑按占地设置实体碰撞，保留门架、鸟居和岩拱的通行空间。
- 秋名山近路两侧改用樱花，保留远景红枫、杉林和雪山视野。第四区改为雾泽雨林，增加林间晨雾、浅水带和水边高草。四轮涉水溅起水珠，后轮留下泥印。驶过草丛会压弯草叶，离开后逐渐回弹。
- 已清理重复车辆压缩包、退役车型中间文件和失效的测试缓存，共 95 个文件约 538 MiB。保留在用素材、源文件、存档和启动所需的着色器缓存。
- ApexInfiniteEditor Win64 Development 编译及驾驶、八车巡航、定圆、建筑碰撞、压草、涉水泥印、路边设施、细节道具、界面和巡游十项测试通过。八车各自动驾驶 9,150 米。两次 1600×900 高画质完整光追 Capture 通过，山路帧时间中位数由 5.9 增至 6.4 毫秒，P95 由 7.2 增至 7.9–8.0 毫秒。实机图和检查记录见本机 `qa/narrow-check.md`。

## 2026-12-26 · 雨林窄路、秋名山樱廊与座舱仪表

- 雨林主路由 11.6 米渐收至 8.8 米，驶出时恢复。移除该段护栏、碰撞和红白路缘，草丛从湿土路肩探进路面。泥潭按里程固定，平坦的行驶面上由后轮实际位置压出两道泥印，保留最近约 48–64 米，切区或重置后清除。路肩判定和车轮高度随宽度一起变化。
- 秋名山的白线之间约 8.3 米，保留线外铺装路肩。低角度暖阳照过樱花、枫树与杉林，路边有白花、草穗和落叶。0.57 公里附近树冠打开，能看到蓝牌和富士山。电杆增加黄黑警示套，修正沥青裂缝过宽和山体切面出现在平地的问题。
- 八车恢复实时车速、转速、挡位及换挡提示，按车型使用圆形指针或分段转速条。导航改在左上角 HUD 显示路线、大区和本圈里程，座舱内不重复叠加车外仪表。
- 增加可选的[本机光追缓存预热工具](Unreal/ApexInfinite/Tools/warm-driving-shaders.mjs)，正常启动不额外执行。驱动更新后一次慢启动的两批光追管线创建合计 52.38 秒。在同一电脑、相同极致画质和完整光追下，预热后两次复启动到日志首帧约 14.1 和 13.9 秒。八车和四区预热均已运行，保留用户设置和存档。
- ApexInfiniteEditor Win64 Development 编译通过。实测八台车分别自动行驶 9,150 米，最大横向偏差 35.7 厘米。驾驶、50 米定圆、八车换挡灯、泥印和场景巡游通过。1600×900 高画质完整光追下，山路帧时间中位数从 5.5 增至 5.9 毫秒，P95 从 6.9 增至 7.2 毫秒。实机图与测试记录见本机 `qa/akina-rainforest-check.md`。

## 2026-12-26 · 四区环线与雪山远景

- 一圈仍为 9 公里。秋名山、雪路、沙漠、雨林越野从 0、2.60、4.70、6.80 公里依次开始。车库和暂停菜单都能直接选路段，车外小地图显示区名和本圈里程，移除 Q/E 切季节。跳转不增加累计里程。
- 秋名山起点和雪路前方能看到富士山与两侧雪岭。在车库点「雪路」即可从 2.85 公里处出发。雪路增加轮迹与积雪路肩，沙漠集中布置砂岩拱门、绿洲和风泵。雨林用高低错落的树冠、盘根和阔叶围住平坦泥路，浅车辙通过贴图呈现，保留原有抓地力和漂移参数。模型来源、改动与署名见[四区说明](docs/four-regions.md)。
- 道路与地形按里程复用分块和混合权重，远山不参与光追、投影与碰撞。修正跨圈后路面纹理拉伸、起点误标为雨林、天空遮住雪山，以及初版坡度改动影响路肩滑行和建筑落点的问题。
- 按地形分块内各类实例的实际空间范围剔除远处树丛，给弯道回头段、镜头和路肩留出余量。1600×900 高画质完整光追下，山路帧时间中位数与 P95 从四区首轮的 6.3 / 7.7 毫秒降至 5.5 / 6.9 毫秒。改图前为 5.4 / 6.1 毫秒，驱动从 621.24 变为 621.47。新旧结果来自单次测试，本机截图与日志索引见 `qa/four-regions-check.md`。
- ApexInfiniteEditor Win64 Development 编译成功，8 项自动化全部通过，覆盖驾驶、八车自动驾驶、50 米定圆、路边建筑、沿路道具、车库和暂停选区、全程巡游与画面采集。八台车都行驶了 9,150 米，最大横向偏差 35.7 厘米。

## 2026-12-26 · UE 桌面版八车车库

- 车库改为两排，每排四台。保留原四车及其存档标识，新增 Lamborghini Aventador Roadster、McLaren 600LT、Ferrari LaFerrari、Pagani Utopia。鼠标选车和 Tab 切换均覆盖八台车，每车六种预设色和五个改装槽。
- 新增车辆使用原车内饰、独立方向盘、四轮与卡钳，座舱继续只显示速度和随行地图。LaFerrari 的座舱视角单独调整了方向盘大小与高度，切回车外恢复原位。原车自带的完整车轮分组优先，避免轮拱细节跟着轮胎转。
- 删除网页版、离线 HTML、前端构建和测试入口。UE 继续使用的模型与 CC0 环境素材迁入 `Unreal/ApexInfinite/SourceArt/Models` 和 `Scenery`。榛名地形、石墙、岩壁、富士山和雪山组合已核对入库，四区实施情况见上方记录。
- ApexInfiniteEditor Win64 Development 编译成功。11 项自动化通过，包括驾驶、定圆、八车车库与实车网格、灯光和转向、改装存档、UI 及车辆截图。八台车均自动驾驶 9,150 米，最大横向偏差 35.7 厘米。另起进程读回八车改装成功。实机记录见 `qa/light-eight-final.log`、`qa/light-eight-final-readback.log` 和 `qa/light-eight-final-shots/`。
- 1600×900、高画质、完整光追的山路测试，旧版中位数和 P95 分别为 5.8 和 7.1 毫秒。初次整合为 6.1 和 8.9 毫秒，最终版 1,824 帧为 5.4 和 6.1 毫秒。三次记录分别见 `qa/light-nav-perf.log`、`qa/light-eight-perf.log`、`qa/light-eight-final-perf.log`。单次差异受缓存与机器负载影响。

## 2026-12-26 · 座舱导航与沙漠坡面

- 两端的座舱仪表只保留左侧实时车速和右侧数字地图。路线根据真实道路、车辆位置和车头方向更新。方向盘继续联动，屏幕角落不再重复显示仪表。其他视角仍显示完整行车信息。
- Bugatti Divo 使用原仪表槽、冰蓝路线与白色箭头。Lamborghini V12 Vision Gran Turismo 使用金色斜网格，Mercedes-AMG GT3 使用紧凑的竞速字体和青绿色路线，Porsche 911 Carrera 4S 使用细线地图和红色指针。桌面仪表以 1280×512 绘制，网页以 1024×384 绘制。
- 桌面版移除沙漠坡面 14 处独立橙色岩柱，保留沙丘、岩拱与道路。四大区尚在[规划阶段](docs/four-regions.md)，本次保留 Q/E 切换季节及现有车辆操控。
- 桌面版通过 ApexInfiniteEditor Win64 Development 构建、Drive、Handling.Skidpad50m、NewCars.Visual、Vehicle.Shots 和 WorldTour。新增仪表左右两侧像素检查，使用 `-ApexNavProbe` 核对四台车的三位数速度，环线巡检确认没有残留岩柱。见 `qa/light-nav.log`、`qa/light-nav4.log` 和 `qa/座舱导航.html`。
- 网页版通过类型检查、动力学 56/56、单文件构建、断网加载和浏览器 111/111。离线测试覆盖四车仪表、方向盘联动、左右弯和车头方向。见 `qa/nav-web-*.log`。
- 同机 RTX 5060 Ti、1600×900、默认高画质完整光追，Capture 山路段上次 1387 帧，中位 7.1 ms、P95 8.8 ms。本次 1682 帧，中位 5.8 ms、P95 7.1 ms。单次测量不用于归因。见 `qa/light-finish.log` 和 `qa/light-nav-perf.log`。

## 2026-12-26 · 实时光照与反射

- 桌面版在「设置 → 画面 → 硬件光追」提供「关闭」「仅反射」「完整」。兼容硬件的新用户默认使用完整光追，旧版已开启反射的存档沿用「仅反射」，关闭的仍为关闭。车库和行车相机共用这一选项。「仅反射」让车漆映出视线外的环境，「完整」加入 Lumen 间接光和阳光软阴影。仍可单独关闭动态阴影。
- 不支持硬件光追的设备会自动切换至屏幕空间反射。高画质和极致档支持虚拟阴影贴图及体积雾，均衡档使用成本较低的级联阴影。调整了树荫、座舱和轮毂的暗部曝光，天光采集点随公路移动，沙漠边界的地面反光与环境色连续过渡。
- 网页版「极致」档根据画面中的深度计算反射和接触遮蔽。未命中时使用环境反射。加入移动云影、叶片透光和更稳定的太阳阴影。均衡、流畅档跳过屏幕空间光线步进。网页端无需硬件光追。
- 修复镜像护栏发黑、春季路面亮斑、首次启动画质与手选不一致及光追偏好重启后重置的问题。网页展台倒影在屏幕下缘平滑渐隐，减轻车轮倒影断边。
- 桌面版通过 ApexInfiniteEditor Win64 Development 构建、Drive、Handling.Skidpad50m、NewCars.Visual、Roadside、UI、设置重启回读和 Capture。山路双侧 8316 个护栏三角面的朝向与法线检查全部通过。GPU 记录确认运行了硬件反射命中点着色、Lumen 硬件光追、光追阴影和体积雾。详见 `qa/light-ux.log`、`qa/light-ux-reload.log`、`qa/light-finish.log`。
- 同一台 RTX 5060 Ti，1600×900 输出，相同引擎画质分组与渲染比例的山路段。改动前 2963 帧，中位 3.3 ms，p95 4.0 ms。新版完整光追 1278 帧，7.7 / 9.3 ms。禁用硬件光追 1805 帧，5.3 / 6.7 ms。日志为 `qa/light-before.log`、`qa/light-matched.log`、`qa/light-matched-off.log`。另测新版默认高画质完整光追 1387 帧，7.1 / 8.8 ms。
- 网页端改动前后物理检查均为 56/56。类型检查、构建、浏览器测试 109/109、离线版断网切换四车、禁用浮点缓冲的回退测试通过。实机截图对比见本地 `qa/光影对比.html`。

## 2026-12-26 · 缓弯漂移、座舱仪表和车库环视

- 桌面版和网页版的缓弯入漂更渐进，手刹造成的额外减速更小。桌面版按车辆前后各 11 米的曲率区分缓弯与回头弯的入口，保留大弯的原有响应。相同油门、转向和手刹输入下，左右缓弯以 75 km/h 入弯，0.30 秒的侧滑角从 2.42° 降到 0.88°，1 秒后的车头转角从 35.0° 降到 28.5°，车速从 74.07 提到 74.65 km/h。90° 弯以 80 和 90 km/h 进入仍分别以 69.1 和 78.3 km/h 驶出。120° 弯以 140 和 185 km/h 进入仍分别以 122.1 和 168.1 km/h 驶出。
- 持续漂移时后轮烟雾逐渐变浓、扩散更远，恢复抓地后自然散去。桌面版固定打滑强度下，0.4 秒时测得 14 个可见烟团，2.8 秒时为 88 个。两端的擦地声改用随滑移和车速变化的胎面摩擦与橡胶共振，桌面版同时降低了打滑时突出的发动机高音。
- 桌面版的沙漠岩柱沿坡面向下延伸，顶部保留原高度。按实际加载的地面范围筛选远景，减少地面边缘的悬空岩柱和树木。
- 四台车的座舱都有随转向转动的方向盘、实时车速、挡位、转速和发光换挡灯。Bugatti Divo 从原内饰拆出方向盘和拨片，Mercedes-AMG GT3 调整了驾驶员视点。Lamborghini V12 Vision Gran Turismo 和 Porsche 911 Carrera 4S 源模型缺少完整内饰，使用另制的三维仪表台和两种方向盘，仅在座舱视角显示。
- 在开始界面按住鼠标左键左右拖动可环视整车，上下拖动调整高度，松手保留角度，双击复位。网页端也支持触控拖动。桌面版补齐 Divo 的车尾牌照，两端增强日行尾灯和刹车灯的亮度差。网页端将灯罩与车窗分开处理，降低尾部碳纤维件的过强反光。
- 已通过 ApexInfiniteEditor Win64 Development 编译及 Drive、Handling.Skidpad50m、Handling.Tuning、NewCars.Drive/Garage/Visual/Persistence、Roadside、Sound、UI、Vehicle.Shots、WorldTour 和 Capture。左右 50 米定圆均为 6.54 秒，最大半径误差 0.27 米。保留对照日志 `qa/optimize-cabin-entry.log`、`qa/optimize-cabin-mix.log`、`qa/optimize-cabin-suite.log` 及座舱、车尾和沙漠实机截图。
- 桌面版同机同画质 1600×900 山路段 Capture，原版 2886 帧，中位 3.4 ms，p95 4.2 ms。最终版两次分别为 2807 帧和 2755 帧，中位均为 3.5 ms，p95 分别为 4.4 和 4.5 ms。原始记录见 `qa/optimize-cabin-before.log`、`qa/optimize-cabin-finish.log` 和 `qa/optimize-cabin-repeat.log`。漂移实机混音试听见 `qa/optimize-cabin-skid-shots/drift-audio.wav`。
- 网页端更新了离线单文件，并改用 FXAA 处理画面边缘。类型检查、生产构建、56/56 项物理检查和 107/107 项浏览器检查通过。断网打开 `dist/无尽驾驶.html` 验证了四台车的模型、车轮、座舱发光仪表及 45% 转向输入，没有外部请求。测试日志保存在 `qa/cabin-edges-*.log`。

## 2026-12-26 · 四车视野、车轮动画与网页加载恢复

- 网页和桌面版都修正了 Lamborghini V12 Vision Gran Turismo 的座舱边框遮挡，以及 Porsche 911 Carrera 4S 的车内穿模。这两台车的源模型缺少完整内饰，因此采用较高的前向视点。网页端移除了通用黑色挡板，Divo 与 AMG GT3 的视线对准原车仪表。可在本机打开 [驾驶视野对比](qa/驾驶视野对比.html) 拖动查看。
- 两端按前后轮各自的轮心高度计算滚动角度。网页端修复了 AMG 方向盘零件重复旋转和保时捷原车牌被覆盖的问题。桌面版让智能驾驶减速时的刹车灯跟随实际制动，回车库后恢复常亮亮度。保留原有操控参数。
- 网页端加载超过半秒会出现可驾驶的简化车身。真实模型到达后原地替换。下载超时、数据损坏或车轮缺失时，车库可点「重新加载车型」或再次点选当前车，保留车漆。旧请求失败不会影响新车，无效车型链接会回到 Divo。
- 网页换车时减少整份 GLB 的复制，释放离场车型的纹理和几何数据，并避免阴影渲染继续引用旧贴图。正式构建只复制四台在用车型，保留原始素材归档。发布目录少了 2,598,832 字节的旧模型，主脚本从 848,781 缩至 795,241 字节。
- 网页验证已通过类型检查、生产与离线构建、动力学测试 54/54 和浏览器端到端测试 103/103。故障用例直接检查实际界面、车身、请求次数和换车结果。新增 `npm run test:offline` 逐字节比对模型，在断网浏览器中通过 `file://` 载入四车及全部轮组。高画质巡游保存了 20 张截图，涵盖四车、九个区域和四种视角。记录见 `qa/optimize-web-*.log`、`qa/optimize-offline.log` 和 `qa/optimize-visual.log`。
- 桌面版修复了道具测试结束后遗留驾驶状态的问题，让改装测试等车库界面完成布局再点击。`ApexInfiniteEditor Win64 Development` 编译成功，16 项不同的自动化测试通过，涵盖四车驾驶、50 米左右定圆、车库、改装存档与重启读回、界面、音效、路边道具、车辆与全路线截图和帧时间。四车智能驾驶各跑完 9,150 米，最大横向误差 35.3–35.7 厘米。记录见 `qa/optimize-retest.log`、`qa/optimize-verify.log`。
- 同机同画质 1600×900 山路段 `ApexInfinite.Capture` 在修改前为 2,927 帧，中位 3.4 ms，P95 4.1 ms。修改后两次为 2,950 帧，中位 3.3 ms，P95 4.1 ms，以及 2,972 帧，中位 3.3 ms，P95 4.0 ms。表现接近基线。原始记录保留在 `qa/optimize-before-cap.log`、`qa/optimize-after-cap.log`、`qa/optimize-final-cap.log`。

## 2026-12-26 · 桌面版四车替换（Bugatti Divo / Lamborghini V12 Vision Gran Turismo / Mercedes-AMG GT3 / Porsche 911 Carrera 4S）

- 桌面版车库、选车、改装与全部驾驶入口只保留四台用户提供的车型，按 `divo`、`legacy`、`amggt3`、`carrera4s` 顺序排列：Bugatti Divo、Lamborghini V12 Vision Gran Turismo、Mercedes-AMG GT3、Porsche 911 Carrera 4S。旧六台桌面车型的 UE 资产、车库入口、旧地图引用和旧数字索引存档入口已移除；原始素材归档仍保留在 `SourceArt`。
- 四台车使用供给的真实网格、轮组、玻璃、灯组、内饰与涂装贴图及 PBR 参数。车轮按各车供给的轮心枢轴正确落地、旋转与前轮转向，保留独立转向盘（AMG GT3）与卡钳；车漆可在改装页调色并调节亮面/磨砂，AMG GT3 的供给涂装贴图在改色时仍被乘算保留。四车分别配置了适配的座舱、引擎盖、追尾与航拍机位。
- 存档改为按稳定车型 id 读写（`car-divo` / `car-legacy` / `car-amggt3` / `car-carrera4s`），仍兼容读取 v1/v2 记录；旧数字索引的 `car-0..5` 存档不再被读取或选中，但原文件原样保留。Garage 独立查看关卡改为显示 Bugatti Divo。
- 重新编译 `ApexInfiniteEditor Win64 Development` 成功；`ApexInfinite.Drive`（0–100 4.11 s、巡航 9150 m 最大横向误差 35.7 cm）、`NewCars.Drive`（四车 0–100 4.11–4.53 s、100–0 制动 20.36–21.61 m、智能驾驶 9150 m 最大误差 35.3–35.7 cm）、`Handling.Skidpad50m`（左右均 6.54 s / 173.07 km/h / 4.71 g / 0.27 m）、`Handling.Tuning`、`Tuning.Persistence`、`NewCars.Garage` / `NewCars.Visual` / `NewCars.Persistence`、`Workshop.LocalProfiles`（含重启读回）、`UI`（含改装页探针与长车名标签）全部通过，日志无材质编译失败。1600×900 同机两轮 `ApexInfinite.Capture` 山路段为 2962 帧中位 3.3 ms / P95 4.0 ms 与 2968 帧中位 3.3 ms / P95 4.0 ms（此前同机基线约中位 4.4–4.5 ms / P95 5.3–5.7 ms）；四车实机截图共 29 张（`qa/replacement-vehicle-shots/`），报告见 `qa/replacement-vehicles-report.md`。

## 2026-12-26 · 车库车型全名

- 网页版选车按钮分行显示品牌与型号。已在 320×568、390×844、650×375、844×390 和 1280×720 五种视口核对四个全名，文字均位于各自按钮内。Mercedes-AMG GT3 与 Porsche 911 Carrera 4S 的车库和座舱已在浏览器实测。
- 网页版和桌面版车库按品牌和型号显示 Bugatti Divo、Lamborghini V12 Vision Gran Turismo、Mercedes-AMG GT3、Porsche 911 Carrera 4S。网页版选车按钮和暂停界面均显示全名。已通过网页类型检查和构建，桌面版实机验证随四车替换进行。

## 2026-12-25 · 桌面版环线四区道具与标牌

- 神社入口告示牌和休息区路线图分别使用独立的文字与地图贴图。UE 导入日志已确认两块板面均绑定对应材质。
- 神社、发卡弯路边、休息区和沙漠四组共 28 个模型已导入 UE。导入结果见 `qa/antigravity-microprops-import.log`。
- 每圈实际摆放 21 种道具，共 37 处。神社段 4 处，约 1.3 km 的发卡弯有反光桩、排水篦和轮胎堆等 13 处，约 1.6 km 的休息区有路线图、座椅和望远镜等 9 处，约 5.3 km 的沙漠路段有铁丝围栏、风滚草和油桶等 11 处。
- 本轮桌面构建、道具摆放、世界巡游、路侧设施、驾驶和 50 米定圆测试通过。巡游共 36 张实机截图，四区摆放明细见 `qa/antigravity-microprops-test.log`。
- 全部四区道具接入后，1600×900 山路两轮采样分别为 2168 帧和 2193 帧，中位帧时间均为 4.5 ms，P95 分别为 5.6 和 5.5 ms。仅神社组版本两轮均为中位 4.4 ms、P95 5.3 ms。

## 2026-12-25 · 桌面版鸟居与神社微道具（A 组神社套件）

- 在 9 km 环线既有鸟居（站坡 1005.6 m）与右侧山坡神社（站坡 1112.0 m，横向 +18.2 m）周围接入 A 组原创微道具 4 件，每个 9 km 循环各 1 件并随现有地标循环重复：神社告示牌（鸟居前左侧，站坡 1000.8 m、横向 -10.90 m，面向来车，偏航 82°）、五级石阶（神社正前，站坡 1112.0 m、横向 13.26 m，按坡面逐实例微调高度并贴合神台）、手水舍（神社前左侧，站坡约 1115.3 m、横向 13.30 m）与绘马架（神社侧旁，站坡约 1117.8 m、横向 16.80 m）。A 组 8 个源 GLB 全部入库为 `/Game/World/MicroProps/Meshes/SM_Micro_*`（含实例化兼容的 14 个 `M_Micro_*` PBR 材质，顶点色风化乘算与纸灯自发光），源素材库未改动；既有鸟居/神社自带的石灯笼、注连绳、赛钱箱与小告示保留，不再重复摆放石灯笼、石灯笼对、注连绳与赛钱箱。
- 新增独立的微道具摆放文件 `ApexMicroProps.*`（世界子系统 + 实例化网格组件）与 `ApexMicroPropsTest.cpp`，由现有鸟居/神社地标变换推导摆放，未修改 `ApexRoad.*`、`ApexGameMode.*` 或世界脚本，因此无需与植被工作人员协调共享文件编辑。所有摆放件均位于路侧安全净空外（距道路中心 ≥10.5 m，石阶/手水舍最低边横向约 11.4–12.5 m，远在 7 m 护栏走廊外），并按实际地形贴地。
- 重新编译 `ApexInfiniteEditor Win64 Development` 成功；`ApexInfinite.MicroProps`（8 件已入库、4 件摆放、道路净空、贴地、无重复灯笼、9 km 循环重复）、`WorldTour`、`Roadside`、`Drive`（9150 m / 最大横向误差 35.7 cm）与 `Handling.Skidpad50m`（左右均 6.53 s / 173.04 km/h / 4.71 g / 0.28 m）全部通过；1600×900 两次 `ApexInfinite.Capture` 山路段为 2238 / 2249 帧，中位 4.4 / 4.4 ms，P95 5.3 / 5.3 ms（接入前同机基线 4.4 / 5.2–5.3 ms），日志无材质编译失败。截图见 `qa/antigravity-microprops-shots/`（`microprops-torii.png`、`microprops-shrine.png`、`microprops-shrine-close.png`）与 `qa/antigravity-microprops-worldtour-shots/zone1-torii.png`、`zone1-shrine.png`、`winter-torii.png`，日志见 `qa/antigravity-microprops-*.log`，报告见 `qa/antigravity-microprops-report.md`。

## 2026-12-25 · 桌面版山路树木与路肩野花替换

- 山路按区域和季节混种素材库的两种樱花、秋枫、日本杉、艾菲尔松和阔叶树，冬季树冠带霜。路肩的草丛与花簇改用素材库野花带的草叶和花头，靠近路面的草花更密，反光桩间距调整为 20 米。
- 桌面驾驶、50 米定圆、路侧设施、调校与存档、车库界面及世界巡游共八项测试通过，巡游留存 36 张截图。1600×900 山路段三次采样的中位帧时间与 P95 分别为 4.6/6.1、4.4/5.3、4.5/5.7 ms。原基线为 4.5/5.6–5.7 ms。详见 `qa/antigravity-world-report.md`。

## 2026-12-25 · 桌面版六车接地阴影

- 六台车的车底新增柔和阴影，阴影随各车的长度和宽度调整，车身与路面之间的距离更容易辨认。
- 加入阴影后重新编译桌面版，驾驶、新车驾驶、50 米定圆、调校与存档、车库界面及场景巡检均通过，六车画面已重新截取。1600×900 山路段两次采样分别为 2197 帧（中位 4.5 ms，P95 5.6 ms）和 2254 帧（中位 4.4 ms，P95 5.2 ms）。加入阴影前两次采样中位均为 4.4 ms，P95 分别为 5.1 和 5.0 ms。详见 `qa/antigravity-vehicles-report.md`。

## 2026-12-25 · 桌面版自然景物写实精修（棕榈/绿洲、侵蚀岩体、密林草丛、水面）

- 绿洲与棕榈重做：原创日期棕榈改为弯曲环纹树干（CC0 `palm_bark` 照片树皮）+ 30 余片多层下弯羽状叶/幼叶/枯叶裙 + 叶轴小叶；绿洲由方块池改为不规则砂岩池（层状岩缘、砾石滩、卵石、内岸巨石、睡莲、芦苇/香蒲丛、9 高 + 2 幼棕榈），保留木桥/凉亭/石灯/OASIS 牌。
- 岩拱/台地改用自然侵蚀造型：`SM_ApexRockArch` 为 26 段连续非对称岩拱（修复背面缺面与悬空边，坡脚 34 块崩积岩块）；`SM_ApexMesa` 为 24 层带竖向沟槽陡崖 + 外挑盖岩 + 穹顶 + 3 根侵蚀石柱 + 38 块坡脚岩块；均配合三平面照片砂岩材质与 3 档 LOD。
- 植被与林下：新原创树骨架（阔叶 A/B 与樱花 A 约 4.0–4.5k 三角面、针叶 A/B 约 1.1k，含 3 档 LOD）、更密的照片叶簇/针叶图集、更密的林缘阔叶/针叶与蕨/灌木/高草/野花带；树根按坡度埋入并跳过陡崖、针叶尺寸收紧；湖岸新增芦苇带，地形新增顶点色 alpha 落叶/腐殖照片层与风纹/地层/宏观色斑变化。
- 水面升级：湖泊与绿洲池改为不透明深青绿菲涅尔水面（天空反光、三层动态涟漪法线、风区强弱变化）；植被加密同时通过树 LOD 与小植被剔除距离回调保持帧时间：1600×900 两次 `ApexInfinite.Capture` 为 2171 帧中位 4.5 ms / p95 5.7 ms 与 2166 帧中位 4.5 ms / p95 5.7 ms（第一轮终版 4.4/4.5 ms 中位、5.5/5.4 ms p95；SSR 实验 7.2/27.3 ms 已回退）。
- 最终构建上 `Drive`、`Handling.Skidpad50m`、`Roadside`、`Handling.Tuning`、`Tuning.Persistence`、`Workshop.LocalProfiles`、`UI`（`-ApexWorkshopProbe`）、`WorldTour` 全部通过，日志 `qa/realism2-*.log`、截图 `qa/realism2-*-shots/`、报告 `qa/realism-polish-report.md`；最终日志无材质编译失败/警告。新增外部素材仅 Poly Haven CC0 `palm_bark` / `palm_tree_bark`，其余沿用第一轮 CC0 素材；未修改车辆/操控/网页文件，未运行网页版构建或测试。

## 2026-12-25 · 桌面版自然景物写实化（CC0 PBR 地表、HDRI 天空、真实植被与地标材质）

- 地表升级为 6 层照片 PBR 混合（草地 `Grass004`、林下 `forest_floor`、三平面岩壁 `rock_face`、沙地 `sand_02`、雪 `snow_02`、砾石 `gravel_ground_01`，均含法线），按生物群系/坡度/海拔/湖岸/冬季积雪/路肩实时混合；路面改用干净骨料 4K `asphalt_04` 并加入磨损、车辙色、随季节/沙漠变化的湿斑；标线磨损、修补块/裂缝使用同一 PBR；实例岩石改为三平面照片岩石，湖水改为菲涅尔 + 动态涟漪法线水面。
- 植被升级：原创枝干重新蒙皮 CC0 真实叶片/针叶照片合成的 1024 RGBA 叶簇图集（阔叶 A/B、杉/松 A/B、樱花 A），新增真实照片模型灌木、蕨、草丛、高草/芦苇、野花（2 种）、多肉仙人掌与巨石/岩石；春季花树大道/神社樱花、秋季红金叶色与冬季霜白（Frost）保留并增强；沿路蕨类与草丛密度提升。
- 天空/光照/后处理：新增 5 套 CC0 4K 纯天空 HDRI（Kloofendal 48d/38d、Evening Road 01、Kloofendal Overcast、Belfast Sunset）按季节/分区混合，HDRI 太阳方位与方向光对齐，沙漠紫橙落日分级，春夏蓝天积云、冬季阴云；重调太阳/天光/雾与季节白平衡；新增 Bloom、锐化、胶片色调、对比/饱和与暗角后处理。Lumen GI/反射与组件体积雾经实测后因帧时间与画面变暗原因关闭（`r.VolumetricFog=0`，Lumen 保持 0/0）。
- 礼拜堂与 16 类地标的主要材质替换为 CC0 真实照片 PBR（石墙、灰泥、板岩、木纹、砾石、陶瓦、锈蚀瓦楞、朱漆木纹、砂岩崖壁等）；岩拱/台地/绿洲改用世界空间三平面砂岩材质并叠加地层明暗；玻璃花窗/灯/招牌保持。地标几何、位置、净空与循环一致性未变；路面/护栏碰撞、9 km 环线、分区与 32 m 牌 / 130 m 教堂 / 288 m 观景牌未变。
- 重新编译 `ApexInfiniteEditor Win64 Development` 成功；`ApexInfinite.Drive`、`Handling.Skidpad50m`、`Roadside`、`Handling.Tuning`、`Tuning.Persistence`、`Workshop.LocalProfiles`、`UI`（`-ApexWorkshopProbe`）、`WorldTour` 全部通过（日志 `qa/realism-test-*.log`、`qa/realism-tour.log`，截图 `qa/realism-tour-shots/`、`qa/realism-cap{1,2}-shots/`、`qa/realism-roadside-shots/`、`qa/realism-ui-shots/`）；1600×900 两次 `ApexInfinite.Capture` 山路段为 2226 帧中位 4.4 ms / p95 5.5 ms 与 2225 帧中位 4.5 ms / p95 5.4 ms（上一版 3.9 ms / 4.5–4.6 ms；Lumen 实验 7.0 ms / 8.6 ms 已记录并回退）。最终日志无材质编译失败/警告。全部新增外部素材为 CC0（Poly Haven / ambientCG），来源与作者见 `Unreal/ApexInfinite/SourceArt/Natural/CREDITS.md` 与 `qa/realism-report.md`；未修改车辆/操控/网页文件，未运行网页版构建或测试。

## 2026-12-24 · 桌面版世界多样性地标与发卡弯

- 九区 9 km 主线新增 16 类原创程序化地标（每圈 128 个实例）：青峰山道入口的朱红鸟居、山腰神社、山顶木构旅馆、六组发卡弯的蓝色 `R=15` 弯道牌 + 红白凸面镜 + 马歇尔岗、湖畔木船屋与栈桥、田野旅馆与风车、高山/红叶山脊的城堡残塔、荒漠跨路砂岩拱门、加油站+汽车旅馆前哨、砂岩台地绿洲（椰枣树/凉亭/水池）、层状平顶台地群与两条木电线杆线。所有网格与牌面均由仓库内 Blender/Python 脚本原创生成，未新增外部素材。
- 发卡弯新增暗红色防滑路面（R ≤ 29.5 m）与红白相间路缘块（R ≤ 34 m），不改变几何与碰撞；春季第 0/1 区新增粉色花树大道与神社樱花，山地针叶更密；第 5/8 区沙漠改为黄昏金色光照（低角度暖阳、紫蓝天光、暖尘雾）。修复了全部地标路牌贴图的行序/上下/左右方向，牌面现在正向可读（APEX FUEL、MOTEL、OASIS、R=15、ROUTE 9 等）。
- 重新编译 `ApexInfiniteEditor Win64 Development` 成功；新增 `ApexInfinite.WorldTour` 覆盖全环地标清单/净空/循环重复与 22 张分区截图；`ApexInfinite.Drive`、`ApexInfinite.Handling.Skidpad50m`、`ApexInfinite.Roadside`、`ApexInfinite.Handling.Tuning`、`ApexInfinite.Tuning.Persistence`、`ApexInfinite.UI`（`-ApexWorkshopProbe`）、`ApexInfinite.Workshop.LocalProfiles` 全部通过（日志 `qa/world-test-*.log`、`qa/world-tour-final.log`，截图 `qa/world-tour-shots/`、`qa/world-capture-shots/`、`qa/world-roadside-shots/`）。1600×900 两次 `ApexInfinite.Capture` 山路段为 2553 帧中位 3.9 ms / p95 4.5 ms 与 2541 帧中位 3.9 ms / p95 4.6 ms（近景基线 2587/2595 帧、3.8 ms / 4.5 ms；`qa/world-capture1.log`、`qa/world-capture2.log`）。本轮未运行网页版构建或测试。

## 2026-12-24 · 车辆外观、轮组、材质与座舱升级

- 三台原创车型同步提升外观与材质：新增原创后车牌（AX-770 / AX-850 / AX-1001）、燃油盖、隐藏式门把手、蜂窝格栅、前后转向灯、倒车灯、Veyron 四联投影前灯与 Huayra 发光头灯组；修正 Huayra 悬浮进气罩与翼尖端板、非 Aventador 方形卡钳穿帮；侧进气风道增加碳纤维导流片。
- 轮组升级为弧形多活塞卡钳、打孔划线制动盘与合金盘帽、中心盖/轮螺栓、重新配色的轮毂与带胎肩花纹块/胎侧压纹的轮胎，转向与滚动动画和车辆操控保持不变。
- 新增车用清漆车漆、斜纹碳纤维、半透明反射玻璃、自发光灯组与标准 PBR 五套母材质；车漆恢复亮面清漆高光，改装页新增「漆面质感（亮面↔磨砂）」滑轨与数值输入，随五槽位方案持久化并兼容旧存档；座舱仪表上移、方向盘下移并调整座舱相机，前向视野清晰。
- 重新编译 `ApexInfiniteEditor Win64 Development` 成功；桌面版自动化测试全部通过：`ApexInfinite.Drive`、`ApexInfinite.Handling.Skidpad50m`、`ApexInfinite.Handling.Tuning`、`ApexInfinite.Tuning.Persistence`、`ApexInfinite.Workshop.LocalProfiles`（含重启读回）、`ApexInfinite.UI`（含 `-ApexWorkshopProbe` 漆面质感输入）、`ApexInfinite.Roadside` 与新增 `ApexInfinite.Vehicle.Shots`。1600×900 两次 `ApexInfinite.Capture` 山路段分别为 2535 / 2548 帧，中位均 3.9 ms、95 分位均 4.6 ms（近景基线 3.8 / 4.5 ms），日志见 `qa/vehicle-*.log`，截图见 `qa/vehicle-shots/`。网页版重新构建并通过 46 项动力学冒烟检查。

## 2026-12-23 · 桌面版近景与教堂升级

- 近景植被改为带透明贴图的分层叶簇、针叶与草丛卡片，并补充树皮纹理；近处灌木、岩石、路面和路肩使用新的贴图、法线与细节材质。公路增加修补块、沥青裂缝与接缝，护栏改为带波纹截面的镀锌护栏和工字立柱，路牌换成清晰的三联贴图牌面；湖面加入反光与细波，四季色调保留。镜头附近飘落的花瓣/叶片会近距离淡出，修复了悬浮大块粉色多边形穿帮。
- 礼拜堂重建为可复用的 Blender 资产 `SM_ApexChapel`（4321 三角面、3 档 LOD、12 个 PBR 材质槽）：石砌墙面与转角石、扶壁、尖拱彩窗、板岩屋顶、带百叶钟楼的方形塔楼与尖顶、拱形木门、教堂院墙、墓碑、门廊、常春藤和暖色灯。按 130 m、2380 m、6380 m（每 9 km 循环）放置，地基沉入地形。
- 为控制性能，植被改为单层卡片并保留三档 LOD，太阳动态阴影聚焦到 90 米单级联，保留车身与近处路边投影。1600×900 两次 `ApexInfinite.Capture` 山路段分别为 2587 帧中位 3.8 ms、95 分位 4.5 ms 和 2595 帧中位 3.8 ms、95 分位 4.5 ms；与文档基线 3.1 ms / 3.7–3.8 ms 相比约增加 0.7 ms，比近景改动中段 4.8–4.9 ms / 5.7–5.8 ms 明显回落。日志见 `qa/nearfield-final-build.log`、`qa/nearfield-final-cap1.log`、`qa/nearfield-final-cap2.log`。
- 重新编译 `ApexInfiniteEditor Win64 Development` 成功；桌面游戏模式自动化测试全部通过：`ApexInfinite.Drive`、`ApexInfinite.Handling.Skidpad50m`、`ApexInfinite.Handling.Tuning`、`ApexInfinite.Tuning.Persistence`、`ApexInfinite.Workshop.LocalProfiles`（`qa/nearfield-final-tests.log`）、`ApexInfinite.Roadside`（`qa/nearfield-final-roadside.log`）和 `ApexInfinite.UI`（含 `-ApexWorkshopProbe`，`qa/nearfield-final-ui.log`）。已查看 `qa/nearfield-final-roadside-shots/roadside-chapel.png`、`roadside-chapel-close.png`、`roadside-sign.png` 以及 `qa/nearfield-final-cap1-shots/` 的 `mountain-pass.png`、`drive.png`、`open-road.png`、`lake.png`、`winter-switchback.png`，确认近景、教堂、路牌和四季光影正常且无悬浮多边形；本轮未运行网页版构建或测试。

## 2026-12-23 · 桌面版实机验证（调校输入、光影与路边风景）

- 驾驶场景接入 UE 太阳光、天光、大气与距离雾，春季山路、湖区和冬季发夹弯的天空、远山、护栏与车身受光面更清晰。调校页滑轨两端显示范围和中文效果说明，右侧数值框可直接点击输入。
- 桌面版游戏模式自动化测试全部通过：`ApexInfinite.Drive`、`ApexInfinite.Handling.Skidpad50m`（左右定圆 6.53 s、173.04 km/h、4.71 g，最大半径误差 0.28 m）、`ApexInfinite.Roadside`、`ApexInfinite.Handling.Tuning`、`ApexInfinite.Tuning.Persistence`、`ApexInfinite.UI`（含改装页数值输入 TuneNumeric0/2、PaintNumeric0、上限截断、Esc 取消与零制动力）和 `ApexInfinite.Workshop.LocalProfiles`。日志见 `qa/dec23-verify-tests1.log`、`qa/dec23-verify-roadside.log`、`qa/dec23-verify-ui.log`。
- 以 1600×900 同画质复跑两次 `ApexInfinite.Capture`：山路段 3162 帧中位 3.1 ms、95 分位 3.7 ms，3157 帧中位 3.1 ms、95 分位 3.8 ms；基线为 2938 帧中位 3.3 ms、95 分位 4.5 ms 和 3022 帧中位 3.2 ms、95 分位 4.0 ms。日志见 `qa/dec23-verify-cap1.log`、`qa/dec23-verify-cap2.log`。
- 已查看截图：`qa/dec23-verify-cap1-shots/pre-drive.png` 和 `qa/dec23-verify-ui-shots/workshop.png` 确认操控/车漆数值框、范围与效果说明正常显示；`qa/dec23-verify-roadside-shots/roadside-sign.png`、`roadside-chapel.png` 确认黄色右转箭头和礼拜堂清晰可辨；`qa/dec23-verify-cap1-shots/mountain-pass.png`、`drive.png`、`winter-switchback.png` 确认光影可读性改善。本轮未运行网页版构建或测试。
- 修正出发前调校、改装和保存提示面板中 M 键静音被面板按键处理拦截的问题（数值输入过程中仍不触发面板快捷键）；数值编辑结束或拖动滑轨后焦点明确回到面板，保留回车/ Esc 数值编辑与出发前回车确认驾驶的行为。重新编译 `ApexInfiniteEditor Win64 Development` 后，`ApexInfinite.UI`（含 `-ApexWorkshopProbe`）、`ApexInfinite.Drive`、`ApexInfinite.Handling.Tuning`、`ApexInfinite.Tuning.Persistence` 全部通过，日志见 `qa/dec23-verify-build3.log`、`qa/dec23-verify-ui2.log`、`qa/dec23-verify-tests2.log`。

## 2026-12-23 · 桌面版调校输入

- 暂停、出发前调校和改装页可点击操控数值直接输入，改装页的车漆 RGB 也支持输入。回车或移开焦点应用数值，Esc 取消本次编辑。每条滑轨两端标出实际范围和效果，操控滑轨保留推荐标记。
- 已在源码中核对四项操控范围、三个颜色通道及面板按键路由；桌面版实机验证见上方「桌面版实机验证」条目。

## 2026-12-23 · 桌面版路边风景

- 起点后 32 米的黄色箭头提示第一个右弯。130 米处右侧的小礼拜堂有彩窗、开放式钟楼和铜绿色尖顶。沿途九个区域还设有弯道箭头和蓝色观景标志，湖区与枫林各有一座礼拜堂。
- 本次核对了点位表和道路分块的网格提交流程；桌面版编译、自动化测试和游戏内截图见上方「桌面版实机验证」条目。

## 2026-12-22 · 本机试玩版

- 车库新增「改装」。可调整车漆 RGB，在三款车的引擎盖上绘制、撤销和清除笔画。每辆车各有五个本地方案槽位，退出时可保存、放弃或取消。恢复出厂设置可预览原厂外观和驾驶参数。
- 每次从车库开始驾驶前出现调校页，暂停菜单旁也能调节。驱动扭矩、制动力和转向响应以原厂数值为 100%，松手回正量默认 14%。滑轴标明推荐值。
- 桌面版复用车型动画部件、道路采样和粒子变换缓存，减少驾驶时重复查找和分配。新的 50 米半径定圆测试覆盖左右转向。原厂校准下，180 km/h 缓弯峰值侧滑为 0°，缓弯漂移入弯一秒车头偏转为 35.0°。
- 网页版共用四季调色、地形网格和音频节点的构建逻辑。46 项动力学检查和 82 项浏览器端到端检查通过。Blender 和 UE 资源导入脚本共用网格导出、导入和 LOD 处理。
- RTX 5060 Ti 上以 1600×900 重跑两次同一段山路。改动前，两轮中位帧时间分别为 3.6 和 3.5 毫秒，95 分位为 4.9 和 4.4 毫秒。带改装功能的版本使用原厂方案时，中位数分别为 3.4 和 3.3 毫秒，95 分位均为 4.2 毫秒。
# 2026-12-25：六车 UE 车辆与首阶段地标验证

- 已验证桌面版车库入口可选择六车：Aventador SVJ、Huayra R、Veyron 16.4、Ridgeline Coupe、Nordschleife Widebody GT、Nordschleife Track GT3；六车实际模型绑定、轮组/卡钳 rig、驾驶与车库预览路径均通过现有自动化日志检查。
- 已验证每车五个调校/涂装槽独立持久化，且旧 v1 存档可由 v2 读取；保留原有驾驶、定圆与帧时间基线。首阶段山路地标与世界入口保持在现有 WorldTour 资产和日志中，本条不改写旧基线。

# 2026-12-25：Web 六车模型加载与错误恢复验证

- 完成六车 Web 离线集成验证：正常 GLB 加载、车库切换、驾驶物理和单 HTML file URL 均通过。
- 增加 GLB 请求失败或数据损坏时的可见恢复车身与提示，并防止切换车辆后的晚到异步错误污染当前车状态。验证结果：typecheck、smoke 70/70、build、e2e 102/102 和离线 file URL 均成功。
## 2026-12-26 · Web 四车替换

- Web 车库与驾驶选择收敛为四辆 supplied GLB：Bugatti Divo、Future Is Our Legacy、Mercedes-AMG GT3、Porsche 911 Carrera 4S，顺序固定；旧 URL/存档 ID 自动回退到 Divo。
- GLB 统一使用 `BodyPaint` 与 `Wheel_FL/FR/RL/RR` 合同，保留灯光、车漆、相机、自动驾驶和自动变速箱路径；离线单文件仅内嵌四辆当前车辆，旧模型素材归档不纳入 payload。
- 已验证 typecheck、动力学 smoke 基线接口与构建脚本；待四个 supplied GLB 到位后补跑实际模型加载、e2e、离线四车和代表性截图。
## 2026-12-26 · Web 四车最终模型验证

- 四辆 canonical GLB 已接入并验证：Bugatti Divo、Lamborghini V12 Vision Gran Turismo、Mercedes-AMG GT3、Porsche 911 Carrera 4S；所有车辆均加载真实网格，四个 `Wheel_FL/FR/RL/RR` 轮毂、自动变速箱、自动驾驶、转向、灯光、车漆与座舱视角通过浏览器检查。
- `npm run test:smoke` 通过 54/54，`npm run test:e2e` 通过 90/90；旧 `aventador` URL 回退到 Divo，移动端车库保持完整品牌与车型文本。
- 离线单文件已重建并以 SHA-256/字节长度核对四个 GLB 与 `public/models/vehicles` 完全一致；file:// + 无网络检查四车均加载成功、无失败模型请求。
