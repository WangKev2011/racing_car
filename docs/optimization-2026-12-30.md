# 2026-12-30 · 回退至高速智能驾驶与漂移回正并保留漂移完美度打分

## 背景与范围

按要求将项目内容整体回退到 **2026-12-27 · 高速智能驾驶和漂移回正** 基线，仅在其上保留**漂移实时完美度打分与动效**（`ApexDriftRating.h`、`ApexCar` 实时评分逻辑、`ApexHUD` 刻度弧与金色火花动效），同时保留 `AGENTS.md` 和 `.gitignore` 开发规范。

### 已撤销内容

- **PR #3 非评分部分**：收藏练习点（暂停页收藏/返回、车库收藏起点、`FavoriteStationCm` 偏好项）及暂停页个人最佳对照面板。
- **PR #2 全部内容**：H 键观景模式、G 键切高速漂移、手柄摇杆松手归中/焦点修复/手刹重入保护、秋名山 2.06 km 路牌和悬空草丛调整、路肩砂石声渐入。
- **PR #1 图 1 之后的改动**：车库「直接上路」(`Shift+Enter`) 与 Tab 换车、追车镜头抬升/弯道前瞻、屏幕上方弯道分色预告、座舱玻璃车速投影、雪路行车带和中线对比度调整、刹车接管与按住 S 防误倒车、jw 弯心松手回正、高速 AI 走线余量 3.05 m（恢复为 2.70 m）、以及车库换车首帧渲染补丁（`ApexVehicleMesh`）。

## 实测验收（1600×900，高画质、完整光追，离屏）

| 运行环境 | 测试项 | 山路帧数 | 中位数 | P95 | 本地日志 |
| --- | --- | ---: | ---: | ---: | --- |
| 图 1 基线（编辑器游戏模式） | 7 项 | 1,705 | 5.8 ms | 6.8 ms | `qa/ridge-pilot-final.log` |
| 本次回退 + 漂移评分（编辑器游戏模式） | 7/7 通过 | 1,762 | 5.6 ms | 6.5 ms | `qa/revert-pilot-rating-editor2.log` |
| 本次回退 + 漂移评分（Win64 独立版） | 7/7 通过 | 1,095 | 8.8 ms | 9.6 ms | `qa/revert-pilot-rating-standalone.log` |
| 胶囊 HUD + 座舱 AR 评分 + 键盘选车（Win64 独立版） | 7/7 通过 | 1,101 | 8.7 ms | 9.5 ms | `qa/hud-polish-standalone.log` |

## 追加美学与交互优化

- **AI 模式胶囊重绘**：将原直角不透明色块改为圆角半透明玻璃胶囊，加入状态光点、柔和描边和矢量字体，精准嵌入转速表底部开口，不再遮挡表盘刻度。
- **车库键盘选车**：车库支持 `W / A / S / D` 与方向键在两排四列车型间切换并循环。
- **座舱前挡风玻璃 AR 漂移评分**：座舱视角将漂移完美度评分移至方向盘正上方前挡风玻璃区域，采用柔和径向半透明光学底衬，不遮挡路面视野与右侧导航。

- 7 项测试：`ApexInfinite.Drive`、`ApexInfinite.DriftRating`、`ApexInfinite.Handling.Skidpad50m`、`ApexInfinite.SportPilot`、`ApexInfinite.SportFleet`、`ApexInfinite.UI`、`ApexInfinite.Capture`（附加 `-ApexPilotProbe -ApexRatingProbe`）。
- 实机漂移评分探针（独立版）：0.23 s 时实时 30/100，0.83 s 时实时 97/100，出弯结算 85/100（顺弯回正，+99 积分）。
- 八辆原厂车 + 两种极端制动设定均完成 9,150 m 高速智能驾驶，零碰撞，最小车身余量 30.3–31.5 cm（与图 1 基线 30.4 cm 一致）。
- 桌面快捷方式指向的独立版可执行文件 `output/Win64/Windows/ApexInfinite/Binaries/Win64/ApexInfinite.exe` 已更新。
- 遗留与未验证项：未做真人实体手柄、听感或全屏切换测试；因回退了 `ApexVehicleMesh`，车库快速切换至 Lamborghini V12 Vision Gran Turismo 时首帧仍可能出现部件延后显示。
