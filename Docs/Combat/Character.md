# 装备、瞄准与角色表现

[角色与战斗设计](../CombatDesign.md) / 角色操作

角色把输入转换为移动、姿态和镜头变化。调试时先确定观察者：持枪者能同时观察输入和相机，其他玩家只能通过复制状态观察其装备和动作。

## 输入与装备

本地 PlayerController 安装 Enhanced Input 映射。持枪腰射时，按下右键立即进入肩射，移速、散布和镜头同步响应。0.20 秒前松开，沿当前镜头进度继续进入 ADS；按满 0.20 秒再松开，退出肩射。已在 ADS 时，按下保持当前镜头，短按松开退出。在 ADS 中长按也能直接改用肩射。冲刺仍是按下进入、松开退出。[输入映射资产](../../Content/Input/) · [角色输入绑定](../../Source/TPSCPP/Character/TPSCPPCharacter.cpp)

服务器通过武器重叠区域设置候选武器，`OverlappingWeapon` 只复制给拥有者，主机本地玩家直接更新拾取提示。装备输入在权威端执行，客户端向服务器请求。主、副武器各占一个槽位。手中枪挂在角色自定义网格的 `hand_rSocket`，备用枪随身隐藏。更换手中的枪时中断换弹，场内拾枪仅替换同类槽位。[数字键、滚轮和手雷](EquipmentSlots.md)。装备引用复制给所有端；远端据此挂接网格、切换动画层。Iris 左手对位读取武器的 `LeftHandSocket`，在 Control Rig 内用本帧右腕姿势还原握点。[冲刺握持与双端验证](SprintTurnaround.md) [装备逻辑](../../Source/TPSCPP/Components/CombatComponent.cpp) · [角色网格与动画](../../Source/TPSCPP/Character/TPSCPPCharacter.cpp)

| 状态 | 进入条件与玩家反馈 |
| --- | --- |
| Hipfire | 默认状态。装备后使用持枪朝向；准星随水平速度、滞空和武器参数变化。 |
| Shoulder | 持枪腰射时按下右键即进入，结束冲刺，镜头沿时间线过渡，移动速度设为步行速度的一半（当前角色为 150 cm/s）。步枪层站立时用对应方向的 Rifle Walk Start 起步，直行用 Rifle Walk 循环，持续按住右键折返时用 Rifle Walk Pivot。长按松开回到 Hipfire，短按松开继续进入 ADS。 |
| ADS | 右键短按松开后从 Shoulder 切入，换弹中禁止进入。使用武器的第一人称模型偏移、视场角和灵敏度，隐藏普通准星。狙击枪另用镜片材质、遮罩、后处理和分划线表现放大效果。 |
| 冲刺 | Hipfire 下请求冲刺能力；肩射、ADS、换弹标签阻止激活。进入瞄准或开火会结束冲刺。原生步行、冲刺速度分别为 500、1000 cm/s，角色蓝图可覆盖。 |

瞄准状态复制给其他机器，镜头过渡和后坐力由本地玩家驱动。动画实例把开火、ADS、换弹、冲刺标签映射到动画蓝图变量；冲刺对应变量名 `GameplayTag_IsDashing`。远端姿态异常时可沿“服务器标签 → 动画实例映射 → 武器动画层”定位。[动画映射](../../Source/TPSCPP/Animation/TPSCPPAnimInstance.cpp) · [狙击镜](../../Source/TPSCPP/Weapon/SniperWeapon.cpp)

第三人称动画通过 `bUseThirdPersonAimPose` 读取角色的瞄准状态。肩射和 ADS 共用 `Idle_ADS` 待机、上身覆盖和 Aim Offset 的混合逻辑。站立待机沿用序列切换的惯性混合；进入地面瞄准时，武器层逐帧插值混合权重。步枪肩射的四方向起步和循环继续由 `UseShoulderWalkCycle` 选择。调试远端时，先观察 `ABP_Mannequin_Base` 的共享姿势变量，再看武器层的 `UpdateIdleAnim` 与 `Update Blend Weight Data`。Iris 在重定向后显示结果。[共享武器动画层](../../Content/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase.uasset)

## 怎样调右键的点按和长按

1. 在内容浏览器打开 `Content/Input/IMC_Default`。展开 `IA_ADS` 和 `IA_ShoulderAim`，两行都选 `Right Mouse Button`。以后若要把这套操作换到同一个新键，两行一起改。[默认输入映射](../../Content/Input/IMC_Default.uasset)
2. 打开 `Content/Input/Actions/IA_ADS`。在 Details → Triggers 保留一个 `Tap`，将 `Tap Release Time Threshold` 设为 **0.20 秒**。在阈值前松手才切换 ADS，已在 ADS 时只在松开后退镜。[ADS 输入动作](../../Content/Input/Actions/IA_ADS.uasset)
3. 打开同目录的 `IA_ShoulderAim`。在 Triggers 保留一个 `Hold`，将 `Hold Time Threshold` 也设为 **0.20 秒**，关闭 `Is One Shot`。从腰射按下就进入肩射；达到阈值后松手回腰射。如果起点是 ADS，长按达到阈值才离开 ADS 进入肩射。[肩射输入动作](../../Content/Input/Actions/IA_ShoulderAim.uasset)
4. 保存两个动作。两处一起增大可放宽 ADS 点按窗口，两处一起减小可更快从 ADS 长按转肩射。腰射时的肩射起手始终在按下当帧。两个值相同，手势在同一处分界。若 Tap 的时间比 Hold 长，中间一段可能同时满足两者；反过来则可能两者都不触发。

肩射的 `Started` 在按下时生效，`Hold` 判定持续按住，`Tap` 在短按松手时提交 ADS。若换弹阻止进入 ADS，短按松手后结束肩射。左右键同帧按下时先处理肩射，第一枪按当前武器的肩射散布采样。[长按的处理代码](../../Source/TPSCPP/Character/TPSCPPCharacterAimInput.cpp)

## 为什么 ADS 分两段过渡

1. `DoADSStart` 标记 `bPendingADS`，提高当前相机时间线的播放速率并从现有位置继续。第一段调整弹簧臂长度、偏移和第三人称 FOV，终点为肩射视角。
2. `CameraTimelineFinished` 在本地角色仍处于待完成 ADS 时切到第一人称相机。它隐藏第三人称持枪模型，把武器的网格和材质实例交给 `ViewModelWeapon`，按武器插槽和相对变换挂接瞄准镜遮罩。同骨架遮罩可跟随武器姿态。
3. 本地突击步枪在第一人称 Manny 上采样举枪动作，完整 Iris 重定向后用右手持枪，左手贴住护木。第一人称网格隐藏颈部及其子骨。其他武器沿用相机挂枪。相同时间线驱动 FOV 和武器的 `SetAimBlend`。[第一人称步枪的网格、动作和校准](IrisFirstPerson.md) 进度达到 `ScopeReticleShowBlend` 后 HUD 才取分划线纹理。若能放大却看不到分划线，先核对纹理和控件绑定。
4. 退出 ADS 的当帧启用第三人称相机、显示世界角色和武器，收起本地手臂、镜片和分划线。第三人称时间轴从当前位置倒放，弹簧臂、肩部偏移及 FOV 一起回到腰射。举枪中途退出也走这条路径。[相机与模型切换](../../Source/TPSCPP/Character/TPSCPPCharacter.cpp) · [分划线控件](../../Source/TPSCPP/HUD/CharacterOverlay.cpp)

## 肩射切入 ADS 时保持瞄点

交接的参照是**切换前最后一帧第三人称画面的中心**。短按松手后，只要第三人称相机仍在靠近肩部，玩家就可以继续调整瞄点。

1. 肩射时间轴到达终点时，`CameraTimelineFinished()` 读取当前玩家刚看到的画面，沿中心发出无散布射线，取最近的可瞄准表面。
2. 用第一人称眼位指向该点，计算与旧视线的俯仰和偏航差。切换当帧把角差一次加到控制器，保留期间产生的鼠标输入和后坐。朝天空或命中点已落到第一人称眼位后方时，沿用当前朝向。第一人称眼位的水平偏移随玩家视线转动，角色身体转向时准星可以保持在原点。随后继续播放举枪动画和 ADS 变焦。[相机切换](../../Source/TPSCPP/Character/ADSViewTransition.cpp) · [准星尖校准](IrisFirstPerson.md)
3. 开火沿用玩家视口当帧的准星射线。弹道由服务器从世界枪口计算。[开火射线](../../Source/TPSCPP/Components/CombatComponent.cpp)

### 切换帧实测

GameLevel 双人监听 PIE，60 Hz。主机与客户端各用突击步枪，在最后一帧第三人称画面距花坛墙面 3.00 m、15.00 m 处开镜。固定鼠标时，两组距离分别在切换帧产生约 18.45°、2.49° 偏航修正。之后直到退镜控制器朝向保持稳定。原墙面点从第一人称首帧到持稳的投影误差均低于 0.001 px；举枪完成后，枪模准星尖误差也低于 0.001 px。主机与客户端按各自实际视口测量。

两端分别测试了持稳后短按退出和第一人称出现后第 5 帧提前退出。退出状态与第三人称相机激活落在同一采样帧，当帧收起第一人称枪模并显示世界角色。退出到腰射时，第三人称 FOV 从约 70.3° 倒放到 90°，弹簧臂从约 150.5 cm 回到 180 cm，共六个显示帧。ADS 中长按转肩射时则停在肩射视角，松手后再倒放。横移鼠标跨过切换帧并在举枪中开火的测试中，两端视角都持续响应，服务器弹匣各扣一发。朝天空开镜时两端均保留原朝向。

### 旧版连续眼位过渡的对照记录

监听主机和客户端轮流持突击步枪，对准 `WB_ClockCourt_Planter_W` 花坛墙角内侧同一点。距离取短按松手前最后一幅肩射画面的眼位到墙面命中点。以 60 Hz 逐帧记录玩家视图，将墙上原点与枪模准星尖分别投影到各自视口。表中为持稳后两点之间的距离，以实际游戏画面像素计。改前与改后的主机、客户端投影区域均为 960 × 542。

| 玩家 | 墙角距离 | 改前 | 改后 |
| --- | ---: | ---: | ---: |
| 监听主机 | 3 m | 237.616 px | 0.026 px |
| 监听主机 | 15 m | 27.664 px | 0.00085 px |
| 客户端 | 3 m | 237.616 px | 0.026 px |
| 客户端 | 15 m | 27.664 px | 0.00085 px |

固定鼠标时，四组从松手到持稳的最大画面偏差均低于 0.03 px。两端眼位的最大单帧位移从 134.50 cm 降至近处 12.12 cm、远处 12.28 cm。录像按相同输入帧并排播放，先看 3 m，再看 15 m。[客户端半速对照录像](ShoulderToADS.mp4)

**抬枪中移动鼠标和开火。** 在 15 m 处，单独输入鼠标两轴后，主机与客户端持稳朝向相对固定鼠标场景均多出 0.67° 偏航和 0.37° 俯仰。快速横拉并开火时，开火画面的准星射线已移到距原墙角 57.34 cm 处。两端各三种单发测试均被服务器接受。按实际枪口起射方向投影到此次射击目标距离，快速横拉一发在主机偏差小于 0.001 cm，客户端为 0.42 cm。取墙上实际命中特效与开火画面射线命中点的距离，固定鼠标的一发分别为 1.90 / 1.81 cm，快速横拉的一发分别为 10.19 / 10.41 cm（主机 / 客户端）。实测该弹丸的盒体半尺寸为 10 × 5 × 5 cm，启用重力。主机快速横拉的样本中，飞到墙面时弹心已低于起射直线约 3.6 cm，碰撞盒前角先碰到墙面，命中特效生成在接触处。

## 两个网格的职责

角色移动的实测速度、肩射和 ADS 的选片差异，以及 Quinn 到 Iris 的足部轨迹对照，见[基础移动品质评估](LocomotionQuality.md)。

装备时通过 `CustomMeshComponentTag` 寻找自定义骨骼网格，它提供右手挂点，也作为左手变换的参照。武器动画层通过角色主网格的 AnimInstance 链接；淘汰时同一主网格进入布娃娃。排查“能开火但手姿错误”时，可先看挂点上的武器，再看主网格的动画实例与当前链接层。[装备与左手对位](../../Source/TPSCPP/Character/TPSCPPCharacter.cpp) · [状态标签映射](../../Source/TPSCPP/Animation/TPSCPPAnimInstance.cpp)

移动时准星如何变宽、开火时相机如何抬起，见[武器参数与射击](Weapons.md)。两端实际要观察的结果见[战斗进度](../CombatProgress.md)。
