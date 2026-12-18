# 轮廓模型

在 **外观 → 玩家 → Fuser** 中，选择玩家类别，启用 **实体轮廓**，然后选择 **模型：经典 / 人形**。模型和填充不透明度会按玩家类别保存到 `configs/config_appearance.json`。

- **经典**：保留现有的 1.0.48 圆角轮廓渲染器；对于已有配置，它仍然是默认模型。
- **人形**：使用自定义人体轮廓，包括躯干、渐细的四肢、手部、脚部和近似头部装备形状。该模型沿用现有的相机投影和玩家颜色。填充前会合并身体部件，避免重叠区域变暗或关节处出现内部轮廓线。

这些形状是投影近似图，并非角色网格或命中箱。此选项不会改变瞄准点，也不会校正相机对齐。新增的八个视觉关节点会追加在原有 13 个骨骼索引之后；细节关节点缺失时会回退到核心姿态，不会因此导致核心指针就绪状态判定失败。

## 相关代码入口

- `UI/BodySilhouette.h`：人形轮廓几何数据。
- `UI/fuserRender.h`：选择轮廓渲染器。
- `UI/Appearance.cpp`：保存模型配置。
- `UI/render.cpp`：显示模型下拉选项。
- `UI/DxRenderWindow.cpp`：合并轮廓形状。

## 验证

在 x64 Visual Studio Native Tools 命令提示符中运行：

```powershell
python tests/run-silhouette-tests.py
```

测试会执行实际几何逻辑和生产环境 JSON 序列化，不会启动应用程序，也不会访问 DMA 设备。

随后使用 Release x64 配置编译 `MeatyEFTRelease/MeatyEFTRelease.vcxproj`。实时环境下的显示对齐和性能仍需单独验证。
