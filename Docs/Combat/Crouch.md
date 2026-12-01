# 蹲姿移动与战斗

在地面单击 C 切换蹲下和站起。冲刺中按 C 结束冲刺并蹲下，蹲着按住 Shift 请求站立，成功站起才进入冲刺。头顶有遮挡时胶囊保持蹲姿；在障碍下松开 Shift 取消这次冲刺意图。腰射、肩射、ADS 和换弹沿用现有输入。空手保持朝移动方向，持枪保持原有的面向镜头规则。

## 移动、姿势与镜头

以角色移动组件的实际蹲姿为准，使用 UE 原生移动预测、胶囊检查和状态复制。GAS 的 `State.Crouching` 随实际蹲姿变化。默认蹲姿胶囊半高取自官方 Lyra 的 65 cm，蹲速初值 150 cm/s，角色移动组件可调。站蹲切换时补偿本地镜头高度，再平滑落到实际高度。

## 官方动作

对照本地 Epic Lyra Starter Game 的 `Content/Characters/Heroes/Mannequin/Animations/Locomotion`。本项目徒手层、手枪层和步枪层已经引用对应的 `MM_Unarmed_Crouch_*`、`MM_Pistol_Crouch_*` 和 `MM_Rifle_Crouch_*`。复用它们的进出蹲、待机、四向起停与循环、Pivot 和左右 90° 原地转身。各武器沿用已有物品动画层，经 Manny 将姿势传到 Iris。

## 验证

在 GameLevel 双人监听 PIE 中分别操作主机和客户端，检查双方看到的胶囊和动画、持枪与空手移动、低顶站立、冲刺切换以及蹲姿战斗。
