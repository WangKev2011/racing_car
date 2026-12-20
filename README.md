# APEX INFINITE · 无尽超跑公路

> 驾驶兰博基尼 Aventador SVJ、帕加尼 Huayra R、布加迪 Veyron 16.4，穿越春、夏、秋三季与平原、山地、沙漠九大场景的无尽公路驾驶体验。

![tech](https://img.shields.io/badge/Three.js-r187-000?style=flat-square) ![vite](https://img.shields.io/badge/Vite-8-646CFF?style=flat-square) ![ts](https://img.shields.io/badge/TypeScript-5.9-3178C6?style=flat-square)

## 虚幻引擎版

双击桌面「无尽超跑公路 UE5」可进入本机 UE 5.9 驾驶原型。车辆造型、原生工程入口及操作说明见 [UE 工程说明](Unreal/ApexInfinite/README.md)。下文为网页版。 

## 功能亮点

- **高精度程序化超跑模型** — 三台风格迥异的超级跑车全部由代码建模：放样车身曲面、清漆车漆、碳纤维、玻璃、多辐轮毂、刹车卡钳、灯组、尾翼/扩散器、排气与可用的座舱内饰；支持实时换色。
- **无尽程序化公路** — 道路、地形与天空按 9 个场景循环生成，行驶越远世界越丰富，无加载界面。
- **春夏秋 × 平原/山地/沙漠** — 9 大主题区域循环：花海平原、云岭翠谷、湖岸微风、金色麦浪、苍翠山岳、赤焰沙海、枫语原野、暮色枫岭、流金戈壁；Q/E 随时切换季节。地形随里程变化，选定的季节持续生效。
- **完整驾驶模拟** — 七速自动变速箱、转速红线、引擎制动、氮气加速（Shift）、手刹漂移（Space）、路肩/草地减速反馈。
- **智能驾驶（F）** — 自动循迹、弯道预判减速、出弯加速与自动换挡，可随时接管或退出。
- **四套镜头（C / 1–4）** — 追尾、引擎盖、座舱、航拍电影机位，速度感 FOV、车身侧倾与细微震动。
- **车库和仪表** — 玻璃质感的选车、选色按钮，右下角透明转速表集成时速、挡位和氮气余量。鼠标移至底边展开快捷键，移开收起。右上角隐藏的工具栏可切换视角、季节、智能驾驶、声音或暂停。
- **光照与反射** — 车漆和玻璃用环境贴图，路面着色器对车身和座舱的简化椭球做反射射线求交，模拟粗糙沥青上的微弱倒影。没有全场景路径追踪。
- **程序化声浪** — 纯 Web Audio 合成引擎声、风噪、胎噪、氮气与换挡回火，无需任何音频资源。
- **画质三档** — 流畅 / 均衡 / 极致，动态调整渲染分辨率、模型密度、阴影与辉光。

## 快速开始

双击桌面“无尽超跑公路”或直接打开 dist/APEX-INFINITE.html 就能离线游戏，所有素材已嵌入单个 HTML 文件。修改源码后运行 npm run build 可重新生成。

环境要求：Node.js ≥ 20.19（推荐 22 LTS 或更新）以及支持 WebGL 2 的现代浏览器。

```bash
npm install
npm run dev        # http://localhost:5173
```

生产构建与本地预览：

```bash
npm run build
npm run preview    # http://localhost:4173
```

> 需要支持 WebGL 2 的现代浏览器（Chrome / Edge / Safari / Firefox），建议开启硬件加速。

## 操作说明

| 按键 | 功能 |
| --- | --- |
| `W` / `S`（或 ↑ / ↓） | 油门 / 刹车 |
| `A` / `D`（或 ← / →） | 左转 / 右转。松手保持转角，反向按键立即向另一侧打轮。A+D 同按摆正车轮，此后沿当前车头方向直行 |
| `Shift` | 氮气加速（Nitro） |
| `Space` | 手刹（漂移 / 减速） |
| `Q` / `E` | 上一个 / 下一个季节 |
| `F` | 开启 / 退出智能驾驶 |
| `C` 或 `1` `2` `3` `4` | 依次切换 / 直接选择视角：追尾、引擎盖、座舱、航拍 |
| `R` | 复位到路面 |
| `Esc` / `P` | 暂停 / 继续 |
| `Enter` | 在车库界面直接开始驾驶 |

触屏设备会自动显示虚拟转向、油门、刹车、氮气与季节按钮。

## 超跑数据

| 车型 | 引擎 | 马力 | 0–100 km/h | 极速 | 驱动 |
| --- | --- | --- | --- | --- | --- |
| 兰博基尼 Aventador SVJ | 6.5L V12 自然吸气 | 770 hp | 2.8 s | 350 km/h | 四驱 |
| 帕加尼 Huayra R | 6.0L V12 自然吸气 | 850 hp | 2.9 s | 370 km/h | 后驱 |
| 布加迪 Veyron 16.4 | 8.0L W16 四涡轮增压 | 1001 hp | 2.5 s | 407 km/h | 四驱 |

每台车在游戏中的极速、加速与声浪均按上表独立调校。车辆名称与参数仅用于致敬与娱乐展示，本项目与相关厂商无关联。

## 世界路线

每 1000 m 切换一个场景，9 个场景共 9000 m 循环一次：

每个区域均支持春、夏、秋三季。

| 顺序 | 地形与路段 |
| --- | --- |
| 1–3 | 花海平原、云岭翠谷、湖岸微风 |
| 4–6 | 金色麦浪、苍翠山岳、赤焰沙海 |
| 7–9 | 枫语原野、暮色枫岭、流金戈壁 |

## 技术架构

```
src/
  main.ts              游戏循环、状态机、镜头/输入/音效/特效整合、调试 API
  style.css            车库、HUD、暂停与触控界面样式
  game/
    types.ts           共享类型与坐标/接口契约
    catalog.ts         三台超跑参数、车漆与 UI 常量
    cars.ts            程序化超跑模型（车身、轮毂、灯组、内饰、尾焰…）
    world.ts           无尽公路、地形、植被、天空光照、季节与天气粒子
    physics.ts         动力总成、7 速波箱、操控、氮气与智能驾驶 AI
    audio.ts           Web Audio 程序化引擎与风噪
    world-road.ts      道路中心线积分、曲率/坡度、9 区路线时刻表
    world-look.ts      季节 × 地形调色板、雾、光照与天气混合
    world-terrain.ts   路面、标线、护栏、地形、湖面与区域门架几何
    world-props.ts     树木、仙人掌、岩石、花草等实例化植被
    world-geo.ts       程序化贴图与道具几何库
    world-sky.ts       天空穹顶着色器、全景远山、环境贴图与天气粒子
    camera.ts          车库环绕 + 四种驾驶镜头
    input.ts           键盘/触控输入聚合
    effects.ts         轮胎烟雾、越野尘土、速度线
    ui.ts              车库/仪表/暂停/通知/触控 DOM 界面
scripts/
  physics-smoke.ts     车辆动力学与智能驾驶自动化测试
tests/
  e2e.mjs              无头浏览器端到端验收（驾驶、切季、智驾、镜头、暂停、触控）
  visual-tour.mjs      高画质视觉巡游截图（三车、九区、四视角）
```

### 调试 / 自动化接口

浏览器控制台或 Playwright 可访问 `window.__APEX__`：

```js
__APEX__.snapshot()                 // 当前状态快照（速度、挡位、区域、draw calls…）
__APEX__.start('huayra', '#1c4fd8', 'chase') // 直接开始
__APEX__.teleport(4600, 120)        // 跳转到指定里程（米）并设定速度
__APEX__.setCamera('cockpit')       // 切换视角
__APEX__.setSmart(true)             // 开启智能驾驶
__APEX__.simulate(120, 'smart')     // 不渲染，快进模拟 120 秒智能驾驶
```

### 画质与 URL 参数

- `?quality=low|medium|high` 强制画质档位（默认桌面 `high`、触屏 `medium`，也可在暂停菜单切换）。
- `?car=aventador|huayra|veyron&paint=%23ff6a12` 指定初始车辆与车漆。
- `?autostart=1&cam=chase` 跳过车库直接开始（便于演示/截图）。
- `?seed=123` 指定世界生成种子。

## 素材

车辆模型为代码生成。public/scenery 下的本地环境图和表面纹理由 [Poly Haven](https://polyhaven.com/license) 提供，按 CC0 发布。

- [Kiara 1 Dawn](https://polyhaven.com/a/kiara_1_dawn)、[Alps Field](https://polyhaven.com/a/alps_field)、[Kloppenheim 06](https://polyhaven.com/a/kloppenheim_06)、[Drakensberg Solitary Mountain](https://polyhaven.com/a/drakensberg_solitary_mountain) 用于天空和远景。
- 车库车漆与玻璃使用 [Modern Buildings 2](https://polyhaven.com/a/modern_buildings_2) 的建筑广场 HDR 环境反射。
- reflection.jpg 来自 [Spruit Sunrise](https://polyhaven.com/a/spruit_sunrise)，用于车身反射。
- [Asphalt 02](https://polyhaven.com/a/asphalt_02) 和 [Rocky Terrain 02](https://polyhaven.com/a/rocky_terrain_02) 用于路面与地形。

## 验证

```bash
npm run typecheck
npm run test:smoke    # 车辆动力学、漂移与智能驾驶冒烟测试
npm run build
npm run test:e2e      # 端到端验收（需先 build，且本机装有 Chrome / Edge；截图输出到 qa/shots/）
npm run test:visual   # 可选：高画质截图巡游（三车 + 九区 + 四视角），输出到 qa/shots/
```

`test:e2e` / `test:visual` 会自动定位本机 Chrome 或 Edge，并通过 Playwright Core 驱动无头浏览器；如使用其他 Chromium 内核浏览器，可设置环境变量 `CHROME_PATH` 指向其可执行文件。
