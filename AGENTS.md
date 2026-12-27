# 无尽驾驶开发说明

桌面版工程入口是 `Unreal/ApexInfinite/ApexInfinite.uproject`，使用 UE 5.9.0。桌面驾驶逻辑在 `Source/ApexInfinite/ApexCar.cpp`。

- 桌面版编译目标是 `ApexInfiniteEditor Win64 Development`。在游戏模式运行自动化测试 `ApexInfinite.Drive` 检查缓弯、发卡弯、漂移和护栏碰撞，`ApexInfinite.Handling.Skidpad50m` 检查左右定圆。以日志中的测试结果判断通过。
- 帧时间对比使用同一台机器、同一分辨率和画质运行 `ApexInfinite.Capture`。记录山路段的中位数和 95 分位，并保留旧版结果。
- `Unreal/ApexInfinite/SourceArt/Scenery` 保存 CC0 环境图和纹理。调整代码时保留素材和 README 中的出处。UE 车辆和路边模型的制作脚本在 `Unreal/ApexInfinite/SourceArt`，导入脚本在同一工程的 `Content/Python`。
- 修改完成后，在 `CHANGELOG.md` 记录玩家能感受到的变化和已经验证的范围。

## 每轮优化记录与 GitHub 交付

- 每轮优化都要在 `CHANGELOG.md` 新增带日期和主题的记录。写清问题与复现条件、涉及的系统、玩家可见变化、验证方法、实测结果和未解决的问题。未跑的测试明确标为未验证。
- 涉及驾驶手感、画面、加载、性能或多轮试验时，在 `docs/` 持续维护可随仓库阅读的优化记录。按轮次给出改前与改后数据、测试场景、取舍和回归风险。保留旧基线。原始日志和截图放在本地 `qa/`，仓库文档中要有独立可读的结论。操作、设置或启动方式改变时同步更新中英文 README 和相关指南。
- 每轮完成后及时提交代码和文档并推送到 GitHub。先同步并核对远端目标分支，在独立分支按主题提交。已有同一任务的 PR 就继续推送并更新说明，否则向 `main` 创建 PR。验证远端提交与 PR 源分支一致，汇报提交、PR 链接和测试范围。未经要求不强推、不自行合并。
- 提交前检查 `git status`、暂存区文件和 `git diff --cached --check`。用 `.gitignore` 排除构建产物、缓存、测试输出、个人设置、存档、下载压缩包和非工程必需的原始素材。保留 UE 工程依赖、运行资源、源代码、制作脚本、许可和出处。禁止提交密钥或本机私有路径。
- 网络、权限或验证失败时，记录具体阻塞、已完成的提交和待验证项目。故障解决后补推并复核，不能把本地提交当成已发布。
