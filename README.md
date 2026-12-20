# 无尽驾驶

> 一个初中生学习orca，用ai做的一个无聊小游戏（所有均由 AI 生成）

## 虚幻引擎版

打开[游戏启动文件下载包](https://github.com/WangKev2011/racing_car/releases/latest)，下载试玩 ZIP，解压后双击 `StartGame.cmd`。需要 Windows 64 位和 Unreal Engine 5.9.0。更多操作见 [UE 工程说明](Unreal/ApexInfinite/README.md)。下文为网页版。

## 快速开始

打开 dist/无尽驾驶.html 就能离线游戏，所有素材已嵌入单个 HTML 文件。修改源码后运行 npm run build 可重新生成。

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
| `Q` / `E` | 上一个 / 下一个季节，按春、夏、秋、冬循环 |
| `F` | 开启 / 退出智能驾驶 |
| `C` 或 `1` `2` `3` `4` | 依次切换 / 直接选择视角：追尾、引擎盖、座舱、航拍 |
| `R` | 复位到路面 |
| `Esc` / `P` | 暂停 / 继续 |
| `Enter` | 在车库界面直接开始驾驶 |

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
