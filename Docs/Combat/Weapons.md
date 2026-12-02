# 武器数据、开火与换弹

[角色与战斗设计](../CombatDesign.md) / 武器

## 找到正在使用的武器数据

武器优先读 `WeaponDataRow` 指定的表，缺省表为 `/Game/Data/DT_Weapons`；未指定行名时，以武器类名去掉末尾 `_C` 查行。缺表或缺行会输出错误。表行管理弹匣容量、换弹时长、伤害、射击间隔、散布、后坐力、ADS、准星、投射物、动画及特效等配置。弹匣当前余量属于武器实例，角色按[弹种](Ammunition.md)分别携带备弹。核对某把枪的实际参数应读取它使用的表行。[武器数据表](../../Content/Data/DT_Weapons.uasset) · [行结构](../../Source/TPSCPP/Weapon/WeaponData.h) · [加载规则](../../Source/TPSCPP/Weapon/Weapon.cpp)

| 现有武器蓝图 | 原生射击路径 | 关键配置或判定 |
| --- | --- | --- |
| `BP_Pistol` | `AHitScanWeapon` | 从枪口做即时射线检测，比较 Visibility 与 SkeletalMesh 通道，取较近的命中并施加点伤害。 |
| `BP_Shotgun` | `AShotgunWeapon` | 准星中心不叠加普通随机偏移；服务器按弹丸数和当前锥角逐颗检测并结算，一次开火只播放一次枪械动画和抛壳。 |
| `BP_Assault_Rifle`、`BP_SniperRifle` | `AProjectileWeapon`；狙击枪经 `ASniperWeapon` 继承 | 服务器从 `MuzzleFlash` 生成配置的投射物，子弹碰撞时施加点伤害。狙击镜的本地表现沿用同一投射物路径。 |
| `BP_RocketLauncher` | `AProjectileWeapon` 搭配 `AProjectileRocket` | 火箭在碰撞点调用范围伤害，使用武器表的 `Damage` 和 `ExplosionRadius`。 |

蓝图和投射物资产位于[武器资产目录](../../Content/Blueprints/Weapon/)，各类的发射与命中逻辑在[武器源码](../../Source/TPSCPP/Weapon/)。

第三人称长枪的枪托、肩部接触面和支撑手握点由角色 Control Rig 与武器表共同确定。逐枪的坐标、调节方式与双端实测见[第三人称持枪校正](ThirdPersonWeaponFit.md)。

## 98k 单相机高倍镜

模型到效果的搭建步骤见[UE5 高倍镜通用图文教程](Kar98kScopeTutorial.md)，项目取值和实拍见[98k 案例](Kar98kScopeTutorial.md#8-案例98k-的参数与实拍)。

98k 使用现有三维镜筒，举镜时玩家相机收窄视野，镜内和镜外共享同一幅场景。初版以腰射水平视野 90° 为基准，取约 6 倍的中心投影倍率。武器表中的 `ADSFOV` 控制变焦；瞄准过程中目镜玻璃随举枪进度变透明。

98k 的模型是一根长空管，直接把玻璃变透明时，远端内壁和枪管上的前准星会投影到镜窗中央。武器表的 `FirstPersonMaterialOverrides` 在本地举镜时为 `kar98k` 槽选择 `MI_Kar98k_Eyepiece`。材质将观察射线与目镜平面相交，交点落在圆孔内时，裁去这条射线上位于目镜后方的枪身材质像素。目镜前缘、外圈和旋钮仍由原网格绘制，第三人称使用原材质。偏离镜轴时，通光口随眼位缩小。

`OcularCenterAndRadius` 的 RGB 是枪模型局部空间里的目镜中心，A 是通光半径（厘米）。`MI_Kar98k_PeripheralBlur` 的 `PeripheralRadius` 调整镜外虚化强度。98k 使用挂在目镜遮罩上的世界空间 Widget 绘制分划线。准星所在的控件每帧在目镜平面上移动，使红点对应当前玩家最终视图的画面中心。开火和转镜时镜筒可以独立运动。分划线材质跟随实际目镜圆孔裁切，刻线延伸出镜圈时不会显示在镜外环境上。控件边长取目镜直径的 89%，可在角色的 `ScopeReticleDiameterFraction` 调整。贴图只在需要时重绘，沿用举枪到位时显示、退镜时隐藏的时机。更换图案可以编辑[分划线源图](../../SourceArt/UI/T_Kar98k_Reticle.png)后重新导入。

黑边由第一人称目镜上的透明材质绘制。材质比较当前相机与 `ADS_Eye` 的局部位置；持稳时仅镜缘略暗，横向偏眼时出现单侧月牙，眼距过近或过远时清晰圆逐渐收小。`M_ScopeEyeShadow` 的 `PenumbraWidth` 按目镜半径控制渐变宽度（默认 0.32），`LateralResponse` 控制偏眼时月牙移入的幅度（默认 1.4）。目镜把黑边限制在物理开口内，分划线的位置继续由画面中心决定。

目镜遮罩跟随第一人称模型，遮罩内保留原始场景像素。镜外在当前场景颜色上做轻微虚化，近处镜筒保持清楚。稳定举镜时显示带透明背景的分划线，退出 ADS 时恢复第三人称视图。验收使用 GameLevel 玩家视口，检查目镜、外圈环境和分划线，并确认退镜清理。

## 从按下开火到权威结算

1. 本地战斗组件按屏幕准星求目标点。普通武器可按当前准星散布偏移采样，连发由本地 `FireDelay` 定时器驱动，弹匣打空后尝试换弹。
2. 拥有者先播放开火表现和后坐力。非权威拥有者在 HUD 上预扣弹量，并发送 `ServerFire`。服务器取消进行中的换弹，尝试激活 `UGA_FireWeapon`；能力处理弹药消耗与射击冷却，时长通过 `Data.Cooldown` 传入。
3. 服务器在激活成功的分支多播开火。监听主机在多播路径执行，已经预测过表现的拥有者跳过重复播放。服务器执行射线或生成投射物；拥有者使用服务器确认的武器、弹量与请求编号，保留尚未确认的同枪预扣并更新 HUD。[战斗组件](../../Source/TPSCPP/Components/CombatComponent.cpp) · [开火能力](../../Source/TPSCPP/AbilitySystem/Abilities/GA_FireWeapon.cpp)

换弹可由输入或空匣触发。满匣、已在换弹或有限弹药且无备弹时不启动；在 ADS 下先退出瞄准。拥有者可预播换弹蒙太奇。服务器能力持有 `State.Reloading`，普通武器按 `ReloadTime` 等待，完成时按缺口和备弹结算。霰弹枪在每次送弹到位时结算一发，有弹即可开火中断。无限弹药配置免除开火与备弹消耗。[逐发装填的节奏和配置](Ammunition.md#霰弹枪逐发装填)开火或掉落武器会取消进行中的换弹。[换弹能力](../../Source/TPSCPP/AbilitySystem/Abilities/GA_Reload.cpp) · [弹药消耗](../../Source/TPSCPP/AbilitySystem/Abilities/TPSCPPAbilityCost_WeaponAmmo.cpp)

## 冲刺退出与装填收尾

持枪向镜头冲刺后松开 Shift，手臂先随可见身体回转，再逐渐恢复准星指向。霰弹枪自然装填结束时，两手从最后的收手姿势连续接回持枪姿势。动作混合只影响表现，武器按原有时序允许开火。角色默认值的 `Weapon Pose | Recovery` 下可调回到瞄准姿势的时间（默认 0.24 s）和冲刺退出时接回瞄准的水平夹角（默认 75°）。

## 98k 与霰弹枪的自动上膛

两把枪从服务端确认开火时进入同一套武器实例上膛流程。武器表定义开火后等待、机械动作时长、抛壳时刻及参与动作的手。开火当帧扣除一发，下一发同时受射速与本次上膛完成时间约束。上膛期间的新开火输入不积压，ADS 保持当前相机，最后一发完成上膛后交给通用空仓换弹。掉落和换枪停止角色动作，武器实例保留本次上膛时间。

第一人称和世界枪沿用已有机械动作轨道。98k 的右手去枪机握柄。第一人称枪身临时挂到本地持枪网格的根部，以抬手前的握姿为基准，拉栓时枪身轻微侧倾并下沉，闭锁时回正，再挂回右腕。世界枪从当前持枪姿势叠加同一动作，两手跟随移动后的枪机与护木。举镜时保留 ADS 和玩家的相机方向。霰弹枪右手维持握把，左手跟随现有护木骨骼上的握点。服务端确认后观察者按服务器时间采样机械轨道。拥有者从预测开火开始播放，根据服务器时间限制下一发。

| 武器 | 开火后等待 | 上膛时长 | 最早可再开火 |
| --- | ---: | ---: | ---: |
| 98k | 0.50 s | 0.92 s | 1.42 s |
| 霰弹枪 | 0.14 s | 0.61 s | 0.75 s |

`DT_Weapons` 的 `Cycle` 配置负责这些时序。98k 默认侧倾 4°（`BoltBodyRoll`）、下沉 0.7 cm（`BoltBodyDrop`）。高倍镜第一人称绕目镜侧倾，下沉量乘以 `ScopedDropFraction`（默认 0.14），使拉栓中段仍能看见中央红点。已有武器的 `FireAnim` 提供机械骨骼轨道，Iris 的 `Cycle Weapon Hands` 在常规持枪 IK 之后处理上膛。98k 的枪机握点以 `Bolt` 骨骼为参考，霰弹枪使用挂在 `Clip_Bone` 上的 `LeftHandSocket`。

### 上膛音效

`DT_Weapons → Cycle.Sound` 为每把武器配置一条单声道机械音。上膛进入机械动作阶段时，本地执行 `Cue.Weapon.Cycle`。持枪玩家听到近身声，观察者听到从武器抛壳口发出的空间音，距离衰减由 `ATT_WeaponCycle` 配置。声音和机械骨骼共用开火时间戳，迟到的观察者从声音的对应进度开始播放。同一次上膛只发出一次音效。音效剪辑保留拉开、滑动和闭锁的机械声，开火和弹壳落地沿用各自的声音。

| 武器 | 声音资产 | 剪辑对齐点（开火后） | Freesound 来源 |
| --- | --- | --- | --- |
| 98k | `S_Kar98k_BoltCycle` | 枪机到后端约 1.00 s，闭锁约 1.25 s | [EvanBoyerman · Regular Sniper Rifle Shot [w/ Bolt Reload] (Outdoor/Mixed)](https://freesound.org/people/EvanBoyerman/sounds/398348/) |
| 霰弹枪 | `S_Shotgun_PumpCycle` | 护木后拉约 0.17 s，回到前端约 0.38 s | [Krovi · Shotgun Rack Sample.wav](https://freesound.org/people/Krovi/sounds/613801/) |

两条素材均取自公开高质量预览，并以 48 kHz 单声道导入。98k 从约 0.94–1.70 s 取拉栓部分，分段对齐后端与闭锁。霰弹枪采用 B2，从约 0.14–0.60 s 取护木声，缩短前后两段之间的停顿。修改动画时序时，在音频编辑器里根据枪机或护木骨骼的新位置调整剪辑中的机械声。两个 SoundWave 均位于 `Content/Assets/Sound/WeaponCycle`。98k 的 CC BY 3.0 署名及两条素材的改动说明随打包版本分发。[署名文件](../../Content/Credits/ThirdPartyAudio.txt) · [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) · [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)

## 按玩家看到的变化调参

| 现象 | 读取哪些字段 | 在哪里生效 |
| --- | --- | --- |
| 走动、跳跃时准星变大 | `VelocitySpreadMultiplier`、`AirborneSpreadBonus`、`SpreadInterpSpeed` | 取水平速度乘系数，再加插值后的滞空散布，落地后逐渐收回。 |
| 肩射或 ADS 仍然很散 | `ShoulderAimSpreadReduction`、`ADSAimSpreadReduction`、`HipfireMinSpread`、`ShoulderMinSpread` | 先减当前瞄准状态的收缩量，再施加该状态下限。ADS 的最终散布可降至零。HUD 和普通武器的屏幕目标采样使用同一散布值。 |
| 霰弹落点范围 | `PelletCount`、`PelletSpreadMaxAngleDegrees`、运行时当前锥角 | 每颗弹丸在枪口至准星中心的方向附近单独采样；表中的上限约束运行时锥角。 |
| 第三人称开火时的上身动作 | `CharacterFireMontage` | 每发触发 `Cue.Weapon.Recoil`，在 Manny 的 `UpperBody` 插槽叠加动作，由 Iris 重定向。步枪、手枪蒙太奇均用 0.025 秒淡入；本地突击步枪 ADS 的手臂另读 `FirstPersonPoses.FireAdditive`。 |
| 开火时玩家镜头的震感 | `FireCameraShake` | 当前五把武器共用 `BP_CameraShake_WeaponFire`。在其 Root Shake Pattern 里调 X 振幅改变后退距离，调 Roll 振幅改变侧倾，Duration 控制总时长。震动沿相机本地轴播放。 |
| 首发、持续连发表现 | `SingleShotHorizontalRecoil`、`SingleShotVerticalRecoil`、两条 `AutoRecoil…Curve` | 本地相机先取单发幅度，连续开火再按持续时间取曲线，之后叠加扰动。松开开火后按延迟、恢复速度和垂直恢复比例回正，基准是最后一发施加的俯仰。 |
| 射速与弹量 | `FireDelay`、`bAutomatic`、`MagCapacity`、`ReloadTime` | 本地定时器控制下一次请求；服务端 GE 的持续时间取 `max(FireDelay − CooldownTolerance, 0.01)` 秒。换弹能力用弹匣缺口和角色备弹计算装入量。 |

武器在 `PostInitializeComponents` 初次应用行数据，按容量初始化弹匣；`BeginPlay` 再读取表，使已加载的关卡实例取到当前配置，并保留已初始化的弹匣余量。网格、蒙太奇、曲线等可选资源仅在相应引用有效时覆盖已有设置。[数据应用](../../Source/TPSCPP/Weapon/Weapon.cpp) · [准星计算](../../Source/TPSCPP/Components/CombatComponent.cpp) · [后坐力](../../Source/TPSCPP/Character/TPSCPPCharacter.cpp) · [射击冷却](../../Source/TPSCPP/AbilitySystem/Abilities/GA_FireWeapon.cpp)

若武器表现正常但目标生命未变化，继续沿[伤害、复制与命中特效](Damage.md)检查。
