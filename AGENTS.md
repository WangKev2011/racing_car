# 无尽驾驶开发说明

桌面版工程入口是 `Unreal/ApexInfinite/ApexInfinite.uproject`，使用 UE 5.9.0。桌面驾驶逻辑在 `Source/ApexInfinite/ApexCar.cpp`。

- 桌面版编译目标是 `ApexInfiniteEditor Win64 Development`。在游戏模式运行自动化测试 `ApexInfinite.Drive` 检查缓弯、发卡弯、漂移和护栏碰撞，`ApexInfinite.Handling.Skidpad50m` 检查左右定圆。以日志中的测试结果判断通过。
- 帧时间对比使用同一台机器、同一分辨率和画质运行 `ApexInfinite.Capture`。记录山路段的中位数和 95 分位，并保留旧版结果。
- `Unreal/ApexInfinite/SourceArt/Scenery` 保存 CC0 环境图和纹理。调整代码时保留素材和 README 中的出处。UE 车辆和路边模型的制作脚本在 `Unreal/ApexInfinite/SourceArt`，导入脚本在同一工程的 `Content/Python`。
- 修改完成后，在 `CHANGELOG.md` 记录玩家能感受到的变化和已经验证的范围。
