# UE5 高倍瞄准镜实作：从模型到单相机效果

从 UE5 第三人称蓝图模板和一个带镜筒的模型开始，逐步做出可透视的镜窗、略虚化的镜外环境、居中的三维分划线、随眼位变化的软黑边，以及绕枪口的转向惯性。正文用 UE5.8 的常用蓝图节点和材质 Custom 节点，模型尺寸、眼距和相机位置由你自己的资产决定。

## 学习路线

| 想先做出什么 | 做到哪一步 | 这一阶段看什么 |
| --- | --- | --- |
| 能正视目镜，切镜时看向同一点 | [1. 准备模型](#1-准备模型和组件) → [2. 对齐视角](#2-对齐视角) | 肩射瞄的墙角仍在画面中央，眼睛对着镜轴 |
| 看到透视镜窗和镜外场景 | [3. 裁内壁与镜外虚化](#3-材质遮罩与镜外虚化) | 窗内清晰，镜外略软，实体镜圈还在 |
| 得到居中且能被镜圈遮挡的红点 | [4. 三维分划线](#4-做分划线并锁定画面中心) | 目镜移动时红点依旧居中，刻线到孔边消失 |
| 做出仿真但柔和的眼位遮蔽 | [5. 软黑边](#5-用眼位驱动软黑边) | 偏眼出现月牙，改变眼距时清晰区收缩 |
| 鼠标扫动时枪身有重量感 | [6. 转向惯性](#6-转向惯性) | 向右转视角时，枪口后方的镜筒短暂向左偏 |
| 移到自己的武器和角色上 | [7. 迁移与验收](#7-移植与验收) | 可以校准第二把枪，并验证本地与联机表现 |
| 参考一把已经调好的枪 | [8. 98k 案例](#8-案例98k-的参数与实拍) | 对照实拍、参数和实现入口 |

**渲染结构。** 只有正在使用的玩家相机渲染世界。用它的 FOV 放大整幅场景，实体镜筒划出镜窗，后处理让镜外变软。镜内和镜外使用同一透视投影，所以镜外也会跟着变焦。三维 Widget 会生成一张分划线贴图供平面显示，这张贴图只画 UI。

制作时每次只加一层。先用站立、无动作的武器通过验收，再接第一人称手部动画。

## 1. 准备模型和组件

![目镜中心、镜轴和标定眼距](Kar98kScopeGuide/model-calibration.png)

### 1.1 量圆孔并放参考点

1. 导入枪身和镜筒。原模型一体导入也可以。至少让玻璃有独立材质槽，或拆成独立玻璃组件。只有镜筒模型时，可先把它当成整把武器的可视网格，用轴前方的参考点测试惯性。
2. 找到靠眼睛的一端，量内圈的圆心和通光半径。UE 使用厘米。给目镜圆孔中心加一个名为 `Ocular` 的 Socket，局部 **+X 朝物镜，+Y 朝右，+Z 朝上**。Static Mesh 可在 Socket Manager 里添加，Skeletal Mesh 则在镜筒所在骨骼上加。没有 Socket 的资产也可以用 Scene Component 放这些参考点。
3. 从 `Ocular` 沿 −X 放一个 `Eye`。复制 `Ocular` 的朝向，保证两个点共线。先估一个眼距，再用游戏里的观感标定。眼距拉长，镜筒在画面中通常会变小。公式是 `EyePosition = OcularPosition - OcularForward × EyeRelief`。
4. 在枪口或武器前端放 `Muzzle`。记录位置即可，转向惯性以这个**点**为支点。把三个参考的变换用 `Get Socket Transform`、`Transform Space = Component` 读到武器网格空间。
5. 在建模软件做一片圆盘，圆心放在网格原点，面位于本地 YZ 平面，半径等于通光半径。可以从目镜平面复制，也可以新建一片。导入后在网格预览核对圆盘从 X 方向看是正圆。圆盘和武器组件的比例保持 `(1,1,1)`，需要改尺寸时用建模工具改网格尺寸。

坐标有三套。世界空间拿相机与场景命中点。武器网格空间拿 Socket 与枪身像素。以 `Ocular` 为原点的目镜空间拿镜孔半径、平面与实际眼位。如果枪网格导入时朝向任意，只需让 `Ocular` 的轴指对，再按第 3 节做基向量转换。

### 1.2 在第三人称模板里创建原型

打开玩家使用的角色蓝图，在原有相机之外加以下组件。相机和场景组件用单位缩放，`WeaponVisual` 的相对变换保持单位作为起点。

```text
Character
├─ SpringArm → FollowCamera
└─ ADSCamera                         Camera，初始不激活
   └─ GunPose                         Scene，保存校准和惯性后的武器姿态
      └─ WeaponVisual                Static Mesh 或 Skeletal Mesh
         └─ OcularRoot               Scene，取 Ocular 在武器空间的变换
            ├─ ApertureMask          Static Mesh，通光圆盘，写 Custom Depth
            ├─ EyeShadow             Static Mesh，同一圆盘，画透明软黑边
            └─ Reticle               Widget Component
```

- `ADSCamera` 设为 `Use Pawn Control Rotation`。把初始位置放在角色眼睛附近，测试时可暂时隐藏本地原角色的头部或整个角色 Mesh，确保近裁剪面前没有身体穿帮。两个相机组件通过 `Set Active` 切换。
- `WeaponVisual` 是本地第一人称副本。关碰撞和阴影，默认隐藏，进入 ADS 后显示。多人项目用 `Is Locally Controlled` 包住创建、显示、设置后处理等操作，第三人称网格继续作为远端看到的枪。把呈现用的 Primitive Component 设为 `Only Owner See`。调试时先关第一人称开火动画，验证稳态。
- `OcularRoot` 用 `Set Relative Transform` 设置为 `Ocular` 的预先读取值。圆盘组件保持零位置和零旋转。先给圆盘挂亮色调试材质，正视时确认圆盘盖住开口，金属镜圈仍露出。

建议在角色蓝图建 `EnterADS`、`ExitADS`、`UpdateReticle`、`UpdateLookSway` 四个函数，并建以下状态变量。

| 变量 | 类型 | 用途 |
| --- | --- | --- |
| `EyeInGun`、`OcularInGun`、`BaseGunInCamera` | Transform | 标定眼位、目镜和持稳枪姿态 |
| `MuzzleInGun` | Vector | 原始枪口支点 |
| `ApertureRadius`、`EyeRelief`、`TargetFOV` | Float | 目标模型的半径、眼距和瞄准 FOV |
| `bADS`、`AimAlpha` | Boolean、Float | 显示开关及 0 到 1 的过渡 |
| `PendingLookDelta`、`SwayAngle`、`SwayVelocity` | Vector2D | 水平、垂直输入增量及弹簧状态 |

## 2. 对齐视角

先把镜筒中心对准相机，再处理肩射切镜。前者解决“眼睛在哪”，后者解决“眼睛看哪”。

### 2.1 用 Eye 的逆变换摆正模型

用组件空间读取 `Eye` 的位置和旋转。如果 `Eye` Socket 没有复制目镜朝向，用 `Ocular` 的旋转与 `Eye` 的位置组合成 `EyeInGun`。缩放设为 1。把 `Invert Transform(EyeInGun)` 存为 `BaseGunInCamera`，接到 `GunPose → Set Relative Transform`。

```text
EyeInGun       = MakeTransform(EyeLocation, OcularRotation, (1,1,1))
BaseGunInCamera = InvertTransform(EyeInGun)
GunPose.SetRelativeTransform(BaseGunInCamera)
```

`EyeInGun` 把眼睛坐标转换到枪空间，逆变换把枪放到以眼睛为原点的新空间。在原型里，新空间就是 `ADSCamera`。验证时用 `Get Socket Location(Eye)` 与 `ADSCamera.GetWorldLocation` 比较，两点重合。再检查 `Ocular` 的 +X，应该与相机 Forward 平行。目镜面此时就在相机前方的眼距处。

**常见摆位错误。** 画面里镜圈太大时先加眼距，镜圈跑到相机背后时查 Socket 的 +X。眼距要大于相机近裁剪距离，留出转向和后坐的余量。这个阶段只需修改 Socket 和基础持稳变换。

### 2.2 让肩射和 ADS 看着同一个世界点

![肩射相机与第一人称相机看同一个墙面点](Kar98kScopeGuide/camera-cut.png)

在 `EnterADS` 里按这个顺序接蓝图。

1. 用 `Get Player Camera Manager → Get Camera Location / Get Camera Rotation` 读取当前玩家视图。对居中无投影偏移的相机，`Get Forward Vector` 就是当前中心射线。
2. 从这条射线做 `Line Trace By Channel`，忽略自己的 Pawn、武器和第一人称组件，终点用项目射程即可。记录 `Impact Point = P`。
3. 读取尚未激活的 `ADSCamera` 组件世界位置 `NewEye`。命中点在旧视线前方且有足够距离时，用 `Find Look at Rotation(NewEye, P)` 求新朝向，Roll 设为 0。模板中两台相机都跟随 Control Rotation 时，直接 `Set Control Rotation`。如果项目的相机另有后坐或输入增量，用 `Normalized Delta Rotator(NewLook, OldView)` 取偏航和俯仰修正，再加到当前控制旋转。未命中时沿当前控制朝向切镜。
4. 同一帧停用 `FollowCamera`、激活 `ADSCamera`，设置 `bADS = true`，让第一人称网格可见。把 `ADSCamera` 的起始 FOV 设为切换前 `PlayerCameraManager → Get FOVAngle` 读到的值。开一个约 `0.2 s` 的 Timeline，0 到 1 输出 `AimAlpha`，用 `Lerp (Float)` 插值到 `TargetFOV`，每次 Update 调 `Set Field of View`。退镜先恢复第三人称相机，再做镜臂和肩射 FOV 的回落。
5. 分别瞄准约 3 m 与 15 m 的墙角切镜。近点更容易暴露视差，观察中心跨过开镜的那一帧是否还落在原点上。

**怎么算倍率。** 使用相同的视口比例及投影轴约束，把基准 FOV 和 ADS FOV 放到同一个轴上计算。增大中心附近的透视比例 `Zoom` 倍时，用 `TargetFOV = 2 × atan(tan(BaseFOV / 2) / Zoom)`。以腰射水平 90° 为基准，4 倍约 28.07°，6 倍约 18.92°。蓝图可用 `Tan (Degrees)`、`Atan (Degrees)`，或全部转弧度再计算。肩射过渡起点和倍率标定基准可以不同。 [UE Camera Component](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UCameraComponent?application_version=5.8)

## 3. 材质遮罩与镜外虚化

先做枪身内壁的裁切，再用另一片圆盘标记镜内。前者决定几何可见性，后者决定后处理采样。

### 3.1 枪身内壁的射线裁切

![像素在目镜平面之后且射线穿过圆孔时被裁掉](Kar98kScopeGuide/material-ray-cut.png)

复制自己的枪身母材质，保持贴图、法线、粗糙度等连接。设置 `Material Domain = Surface`、`Blend Mode = Masked`、`Opacity Mask Clip Value = 0.5`。给每个可能在镜窗前形成遮挡的枪身材质槽使用相应实例。原材质已有 Alpha Cutout 时，把原 Opacity Mask 与下面的值相乘。

**Custom 节点的接线。**

| 输入 | 材质节点或运行时参数 |
| --- | --- |
| `PointLocal` | `Absolute World Position` → `TransformPosition (World → Local)` |
| `EyeLocal` | `CameraPositionWS` → 第二个 `TransformPosition (World → Local)` |
| `CenterRadius` | Vector Parameter，RGB 写 `OcularInGun.Location`，A 写通光半径。把 RGB 和 A 接到 `AppendVector`，用其 Float4 输出接 Custom |
| `AxisX`、`AxisY`、`AxisZ` | 三个 Vector Parameter 的 RGB，写 `OcularInGun.Rotation` 的 Forward、Right、Up |
| 输出 | `CMOT Float1` → `Opacity Mask` |

可在 `BeginPlay` 给武器创建 MID，通过 `Set Vector Parameter Value` 传中心、半径和三个轴。每把武器的值不同时从它的 Socket 读取。枪身网格的局部空间应与 Socket 的 Component 空间是同一个空间。轴输入是单位向量，姿态旋转时随模型自动正确变换，参数本身保持不动。

```hlsl
float3 eye = EyeLocal - CenterRadius.xyz;
float3 ray = PointLocal - EyeLocal;
float reach = -dot(eye, AxisX);
float advance = dot(ray, AxisX);

// 相机必须在目镜后方，像素必须至少到达目镜平面。
if (reach <= 0.001 || advance < reach) return 1.0;

float3 intersection = eye + ray * (reach / advance);
float2 onLens = float2(dot(intersection, AxisY), dot(intersection, AxisZ));
return (length(onLens) < CenterRadius.w) ? 0.0 : 1.0;
```

公式中的 `reach / advance` 是这条射线上到目镜平面的比例。此处输出 0 时，枪身像素被裁掉，露出它背后的现有场景。初次标定用稳定的物理圆孔，偏眼收窄由第 5 节做。需要枪身开口也随偏眼改变时，可在平方根与半径比较前，用 `saturate` 后的软系数缩放半径，逐步增大效果。镜缘有小漏光时，先核对真实中心与半径，再给平面加亚厘米级的可调容差。

玻璃材质保留独立的 `Translucent` 槽，建一个标量 `AimAlpha`。通过 `Lerp(GlassOpacity, 0, AimAlpha)` 把玻璃从通常外观过渡到透明，避免玻璃自身盖住镜窗。单独的玻璃组件也可以在确认入镜后隐藏。

**验证。** 正视时旋钮和镜筒外圈应完整，圆孔里的内壁应消失。左右偏一点，看枪身轮廓没有大片缺失。如果模型是合并导入的，确保所有参与裁切的材质槽收到同一个光学基准。

### 3.2 用 Custom Depth 标出镜内

1. 打开 `Project Settings → Rendering → Custom Depth-Stencil Pass`，选 `Enabled with Stencil`。`ApertureMask` 使用 Opaque 材质，勾 `Render CustomDepth Pass`，设置 `CustomDepth Stencil Value = 41`。这个数字可改，整套项目为镜窗留一个专用值即可。
2. 对 `ApertureMask` 关闭 `Render in Main Pass`、`Render in Depth Pass`、碰撞和阴影。`Set Visibility` 仍需为真才能写 Custom Depth，退镜再关闭它。调试时用 `Buffer Visualization → Custom Stencil` 检查，仅目镜前的圆盘写入 41。圆盘应朝向相机，背面被剔除时可翻面或让代理材质双面。
3. 建 `M_ScopePeriphery`，`Material Domain = Post Process`，`Blendable Location = Scene Color After Tonemapping`。创建四个 `SceneTexture` 节点，分别读取 `PostProcessInput0`、`CustomStencil`、`CustomDepth`、`SceneDepth`，四个 `Color` 输出依次接到 Custom 节点的 `Source`、`Stencil`、`MaskDepth`、`Depth` 输入。再加标量参数 `StencilId = 41`、`BlurPixels = 2.5`、`DepthTolerance = 0.2`、`NearKeepCm = 60`。Custom 输出 `CMOT Float3 → Emissive Color`。
4. 在 `ADSCamera` 的 `Post Process Materials` 里加此材质实例，或在初始化用 `Add or Update Blendable`。用 `Set Post Process Blend Weight` 从 0 插到 1。这样虚化随本地选中的 ADS 相机启用。优先使用相机自己的设置。

下面的代码可用于使用 UE5.8 的 Custom 节点。`14` 指的是 `PostProcessInput0`，`Source` 的连线提供 SceneTexture 依赖，邻域采样使用同一张场景色缓冲。

```hlsl
bool isScope = abs(Stencil.r - StencilId) < 0.5;
bool throughAperture = isScope && MaskDepth.r > 0.0
    && MaskDepth.r <= Depth.r + DepthTolerance;

if (throughAperture || Depth.r < NearKeepCm || BlurPixels < 0.01)
    return Source.rgb;

float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float2 stepUV = GetSceneTextureBufferSize(14).zw * BlurPixels;
const float2 taps[8] = {
    float2(1,0), float2(-1,0), float2(0,1), float2(0,-1),
    float2(.71,.71), float2(-.71,.71), float2(.71,-.71), float2(-.71,-.71)
};
float3 sum = Source.rgb * 4.0;
[unroll] for (int i = 0; i < 8; ++i)
{
    float2 sampleUV = ClampSceneTextureUV(uv + taps[i] * stepUV, 14);
    sum += SceneTextureLookup(sampleUV, 14, true).rgb;
}
return sum / 12.0;
```

`DepthTolerance` 用来容许同平面附近的深度差。`NearKeepCm` 保护靠近眼睛的枪身和镜圈，先给它一个略大于镜筒到眼睛距离的值，再结合枪身在镜外的长度调整。如果 60 cm 内的墙也变得过于清晰，可把近景保护缩短，或给所有第一人称组件预留单独的深度标识。镜窗完整后再加模糊强度。可先让镜外返回一个浅色调试色，验证边界跟圆盘走，再恢复采样代码。 [Epic 后处理材质与 SceneTexture](https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-materials-in-unreal-engine)

## 4. 做分划线并锁定画面中心

![静止时两中心重合，扫镜时物理圆孔和红点中心分开](Kar98kScopeGuide/reticle-plane.png)

### 4.1 做透明贴图与三维 Widget

1. 在图像工具新建 `1024 × 1024` 透明画布。水平和垂直参考线穿过画布中心。把中心红点画在 `(512,512)`，可先用半径 5–8 像素。四个方向从离中心约 28 像素处画深色细线，线宽可从 4–6 像素试起，每隔约 40 像素加刻度。以透明 PNG 导出。可放大画布绘图后缩回 1024 以得到抗锯齿边缘。
2. 导入贴图时保留 Alpha，设置 `Compression Settings = UserInterface2D (RGBA)`、`Texture Group = UI`。新建 `WBP_ScopeReticle`，放一张 UMG Image，铺满整个方形区域。Brush 选 PNG。Widget 根布局和实际 Draw Size 共同保证贴图正方形。
3. 把 `Reticle` 组件设为 `Space = World`、`Blend Mode = Transparent`、`Pivot = (0.5,0.5)`，关碰撞、投影和 `Window Focusable`。`Draw Size = (1024,1024)`。把局部相对位置归零，设置 `Relative Scale = 2 × ApertureRadius × 0.89 / 1024` 的等比缩放。这里的 0.89 是让分划线略小于通光直径的起始取值。如果圆盘局部 +X 朝镜筒前方，给 Widget 的相对偏航 180° 使正面朝眼睛。在游戏视口确认可见的一面。 [UE Widget Component](https://dev.epicgames.com/documentation/en-us/unreal-engine/widget-components-in-unreal-engine)
4. 新建 `M_ScopeReticleWorld`，设置 `Surface / Translucent / Unlit`。创建名为 `SlateUI` 的 `Texture Sample Parameter 2D`，Widget Component 会把 UI 渲染结果给这个参数。RGB 可经 `EyeAdaptationInverse` 接 Emissive，Alpha 先接 Opacity。把该材质赋给 Widget Component 的材质槽 0，蓝图用 `Set Material`。随后从组件调用 `Get Material Instance` 取得已绑定 `SlateUI` 的动态材质。开启 `Manually Redraw` 时，在内容改变及 ADS 首次显示时调 `Request Render Update`。 [UWidgetComponent 材质参数](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/UMG/UWidgetComponent?application_version=5.8)
5. 先固定 Widget 在镜片中心看一次静止画面。分划线应在镜窗中间且能被镜圈遮挡。进入 ADS 时只在 `AimAlpha` 到达约 0.99 后显示，退出时隐藏。

### 4.2 用视口中心射线求 Widget 必须放在哪

在本地角色或独立的蓝图 Actor Component 缓存当前 Player Controller。把负责瞄具更新的组件 Tick Group 放到 `Post Update Work`，等相机和手部动画求值后再摆放分划线。以下原型从单玩家、无投影偏移的视图开始。正式实现要从该玩家的有效 View Rect 取中心，适配分屏、留黑边或偏轴投影。

1. 取玩家实际视口宽、高各除以 `2.0`。用 `Deproject Screen to World` 读取射线起点 `R`、方向 `D`。蓝图节点可用 Gameplay Statics 版，也可以从 Player Controller 找 `Convert Screen Location To World Space`。这里用游戏视口的像素单位。
2. 取 `OcularRoot.GetWorldTransform`。用 `Inverse Transform Location` 和 `Inverse Transform Direction` 分别把 `R`、`D` 变换到镜片空间。沿平面约定，镜片平面永远是 `X = 0`。若方向 X 太接近零，或计算出的 `t < 0`，隐藏这一帧的 Widget。
3. 求交点后转回世界位置。对 Widget 调 `Set Absolute`，只勾位置，其余继承父节点。每帧用 `Set World Location` 写交点。旋转和缩放仍随目镜。镜头、枪姿态和红点更新在同一帧完成。
4. 当游戏相机使用默认居中投影时，也可用 `PlayerCameraManager` 的位置与 Forward 直接作为射线。开启留黑边或自定义投影时，应读有效视口中心并反投影。C++ 项目可从 `ULocalPlayer::GetProjectionData` 反投影裁剪空间的 `(0,0)`，保留半像素中心。 [Epic Deproject Screen to World](https://dev.epicgames.com/documentation/en-us/unreal-engine/BlueprintAPI/Camera/DeprojectScreentoWorld)

```text
eyeRayOrigin = InverseTransformLocation(OcularWorld, R)
eyeRayDir    = InverseTransformDirection(OcularWorld, D)
t            = -eyeRayOrigin.X / eyeRayDir.X
hitLocal     = eyeRayOrigin + t * eyeRayDir
Reticle.SetWorldLocation(TransformLocation(OcularWorld, hitLocal))
```

由于射线来自最终视口，红点的世界位置会随镜片移动，投影始终在同一画面中心。转向惯性使物理镜圈中心发生偏移，红点仍以相机为参照。

### 4.3 裁掉越出物理圆孔的分划线

1. 用 `Inverse Transform Location(ReticleWorld, OcularRoot.WorldLocation)` 得到真实目镜圆心在 Widget 局部的位置 `C`。默认 Widget 平面沿局部 −Y、−Z 映射 U、V。换算 `CenterUV = Pivot - (C.Y,C.Z) / DrawSize`，再算 `RadiusUV = ApertureRadius / (RelativeScaleY × DrawSize.X)`。假设圆盘和父组件缩放为 1，Widget 等比缩放。
2. 用 Widget 的 MID 写向量 `ApertureClip = (CenterU, CenterV, RadiusUV, 0)`。在材质中用 `TextureCoordinate` 接 `UV`、该参数的 RGB 接 `Circle`、`SlateUI.A` 接 `Alpha`。`CMOT Float1` 接 Opacity。`fwidth` 给圆孔位置保留约一个像素的过渡。
3. 需要查轴向时临时让诊断材质画出由 `CenterUV` 定义的蓝色圆。只移动 Widget 的世界位置，圆应仍贴在物理通光边缘。颜色验证后恢复透明裁切。

```hlsl
float edge = Circle.z - length(UV - Circle.xy);
float aa = max(fwidth(edge), 0.0001);
return Alpha * smoothstep(0.0, aa, edge);
```

**验收。** 临时给 `GunPose` 加一点水平摆角，视口中心与红点应重合，镜圈相对红点移动。把镜圈移到中心射线之外时，分划线应被物理圆孔裁掉。试窗口缩放，排查 DPI 逻辑坐标、桌面分辨率和游戏视口像素混用问题。

## 5. 用眼位驱动软黑边

偏眼时，镜窗里的清晰区域会移动和缩小。你可以把它理解成**通光圆盘里另一块可移动的软边清晰圆**。清晰圆里的透明度低，外面逐渐变黑。旋转镜筒、真实移动相机或改变眼距，都通过这套相对坐标生效。

### 5.1 准备材质和眼位数据

1. 给 `EyeShadow` 圆盘赋 `Surface / Translucent / Unlit / Two Sided` 材质，Emissive 设黑色。圆盘只在 ADS 可见，关碰撞、阴影和它自己的 Custom Depth。第 3 节的 `ApertureMask` 继续提交深度与 Stencil。
2. 设 `Reticle.Translucency Sort Priority = 0`、`EyeShadow.Translucency Sort Priority = 1`，让同平面上的软黑边可以遮住分划线。保持材质的深度测试开启。
3. 给黑边材质创建 MID。Add Vector Parameter `EyeLocal`、`ReferenceEye`，Add Scalar Parameter `ApertureRadius`、`PenumbraWidth`、`LateralResponse`。使用本地最终相机位置，经 `Inverse Transform Location(EyeShadowWorld, EyeWorld)` 计算 `EyeLocal`，每帧写进去。圆盘中心在本地原点时，`ReferenceEye = (-EyeRelief, 0, 0)` 可只设置一次。`EyeShadowWorld` 和 `PointLocal` 使用同一个网格局部空间。
4. 在材质把 `Absolute World Position` 从 World 转 Local 作为 `PointLocal`，两个 Vector Parameter 的 RGB 接同名输入。三个 Scalar Parameter 接同名输入。Custom 节点 `CMOT Float1` 输出到 Opacity。建议 `PenumbraWidth = 0.32`，`LateralResponse = 1.4` 为起点。

```hlsl
float radius = max(ApertureRadius, 0.001);
float2 lens = PointLocal.yz / radius;
float2 lateral = (EyeLocal.yz - ReferenceEye.yz) / radius;
float relief = max(abs(ReferenceEye.x), radius);
float axialError = abs(EyeLocal.x - ReferenceEye.x) / relief;
float axialLoss = smoothstep(0.05, 0.58, axialError);

float2 pupil = lateral * LateralResponse
    * smoothstep(0.025, 0.13, length(lateral));
float radial = length(lens - pupil);
float width = max(max(PenumbraWidth, 0.16), fwidth(radial) * 2.0);
float clearRadius = lerp(1.10, -width, axialLoss);
float shadow = smoothstep(clearRadius - width, clearRadius + 0.18 * width, radial);
float rim = 0.20 * smoothstep(0.78, 1.01, length(lens));
return 0.985 * (1.0 - (1.0 - shadow) * (1.0 - rim));
```

### 5.2 一次只调一个因素

| 想改变什么 | 调整哪个量 | 观察什么 |
| --- | --- | --- |
| 月牙边缘的柔和程度 | `PenumbraWidth`，数值按通光半径归一化 | 固定偏眼位置，观察亮度过渡的宽度 |
| 眼睛横向偏一点时月牙出现得多快 | `LateralResponse` | 向左、向右各移四分之一个半径，月牙应换边 |
| 眼距变化后清晰区缩小得多快 | `axialLoss` 的两个阈值 | 将当前眼距增减约 20%，镜窗应逐渐收小 |
| 居中时镜缘的深浅 | `rim` 的强度和起止半径 | 正常眼位下应保留明亮的中心 |

调试时可给 `EyeLocal` 加一个测试量，保持相机和枪仍在同一机位。例如左右各偏 `0.45 × ApertureRadius`、前后各偏 `0.22 × EyeRelief`。最后再用相机和枪的当前真实变换驱动。看到硬边时先确认使用 Translucent / Opacity，检查 `smoothstep` 两端是否有足够间隔。

## 6. 转向惯性

转向时，摄像机照常响应鼠标。只在第一人称武器上叠一小段绕前端支点的转动。枪口处的支点不被这次旋转搬走，支点后方的镜筒会短暂追不上视角。镜片相对眼睛的位置变化会自动带动黑边，分划线依然按第 4 节更新。

![枪口支点、目镜位移方向和角度回正曲线](Kar98kScopeGuide/sway-pivot.png)

### 6.1 给弹簧喂每帧实际转向量

在角色 `IA_Look` 里准备一份与相机使用同一单位的 `LookDelta`。

1. 鼠标可以用 `输出转角 = MouseDelta × 灵敏度`，单位 °/输入事件。手柄摇杆可以用 `轴值 × 转向速度上限 × DeltaSeconds` 转为角度。本地站稳后验证鼠标向右对应控制偏航增大。
2. 有自己的视角函数时，记住函数调用前后的 Control Rotation。用 `Normalized Delta Rotator` 求出用户输入造成的偏航、俯仰差，再累计到 `PendingLookDelta`。例如模板原型在 `IA_Look` 内先读 `OldControl`，按步进与俯仰限制得到 `NewControl`，执行 `Set Control Rotation`，将两者最短角差加入累计量。已有输入系统也可在玩家的转向输入处记录实际施加的角度。
3. 控制器产生的角度或同一输入函数的前后差能排除切镜、后坐和角色转身等其他变化。避免从武器姿态估算输入。固定相机视角用脚本把枪往左右移，惯性目标应一直为 0。
4. 每个表现帧读走累计值并清零。分别除以帧时长和达到最大摆角所需的速率。输入很快时夹在 `[-1,1]`，防止因为鼠标尖峰导致枪身突然翻转。没有新输入时目标为 0。

### 6.2 从目标角度计算平滑角度

可先用角度插值跑通，再使用下面的临界阻尼更新。蓝图用 `Divide`、`Clamp`、`Exp` 和 Vector2D 的标量运算顺序搭即可。位移和速度是两份状态，开镜和退出时都置零。`dt` 过小时跳过计算，两轴分开 Clamp。

```text
goal = clamp(lookDelta / (dt * FullSpeed), -1, 1) * MaxAngle
omega = 2 / max(0.005, SmoothingTime)

error = angle - goal
drift = (velocity + error * omega) * dt
decay = exp(-omega * dt)

newAngle    = goal + (error + drift) * decay
newVelocity = (velocity - drift * omega) * decay
```

按顺序计算临时值，最后一次性把 `newAngle`、`newVelocity` 写回变量。速度保留上一帧的趋势，所以从右扫切到左扫时枪身会平滑换向，松开后目标为 0，角度逐渐回正。

| 参数 | 可用的起点 | 调法 |
| --- | --- | --- |
| `MaxAngle` | 水平 0.7°，垂直 0.4° | 高倍镜里同样角度看起来更大，先从小摆角试 |
| `FullSpeed` | 120°/s | 越小越容易满幅，慢扫也会更明显 |
| `SmoothingTime` | 0.04 s | 越大跟随和回正越慢 |

### 6.3 用旋转和平移一起围绕枪口

原型的 `GunPose` 直接挂在 `ADSCamera` 下，计算都放在相机空间。每帧从 `BaseGunInCamera` 读取未叠加惯性的位姿。枪口是此时的支点 `M`。

```text
M      = TransformLocation(BaseGunInCamera, MuzzleInGun)
L      = BaseGunInCamera.Translation
Q      = MakeRotator(Pitch = angle.Y, Yaw = angle.X, Roll = 0)
Lfinal = M + RotateVector(Q, L - M)
Rfinal = CombineRotators(BaseGunInCamera.Rotation, Q)

GunPose.SetRelativeTransform(MakeTransform(Lfinal, Rfinal, (1,1,1)))
```

- `RotateVector` 对应蓝图 `Rotate Vector` 节点，向量接 A，Rotator 接 B。`Combine Rotators(A,B)` 的应用顺序是先 A 再 B。上面先把枪转到对齐后的姿态，再在父级相机空间叠一次摆角。输入是持稳姿态与**本次**的角度，每帧都重新计算。
- 绕点变换是 `X' = M + Q.RotateVector(X - M)`。令 `X=M` 就知道支点位置应保持。只改 `Set Relative Rotation` 会绕组件自身原点，枪口和镜筒轨迹随之改变。
- UE 的居中玩家相机以 +X 朝前、+Y 朝右。右转对应正 Yaw，前端为支点时，目镜在支点的 −X 一侧，旋转会让后端朝 −Y 偏，也就是画面左侧。若方向翻转，先查正负和支点位置，再查相机空间是否被当作世界空间使用。
- 枪手动画接入后，`BaseGunInCamera` 换成每帧**经光学校准且尚未加惯性**的姿态。若在网格或 Control Rig 空间求解，把相机中的转动 `Qview` 换到求解空间。设 `V` 把相机轴转换到求解空间，则 `Qsolve = V · Qview · V⁻¹`。枪口位置、关节位置也用同一个求解空间。瞄点和子弹目标继续从玩家实际视图计算。

**按顺序执行。** 累计输入在角色视角函数内完成。表现 Tick 先更新基础姿态和惯性，再读目镜的新变换更新软黑边和分划线。给枪身临时加明显的小摆角，确认相机没被枪的变换拖动，红点在镜圈里保持固定。随后把摆角调回目标值，用 30、60、120 FPS 各做一次相同角速率的扫镜与回正测试。

## 7. 移植与验收

### 7.1 把原型串起来

| 事件 | 建议执行顺序 |
| --- | --- |
| 本地初始化 | 读取三个 Socket 变换和通光半径 → 保存 `BaseGunInCamera` → 放好 `OcularRoot` → 创建枪身、玻璃和黑边 MID → 给 ADS 相机添加后处理 |
| `EnterADS` | 采样当前世界瞄点 → 修正 Control Rotation → 切相机并显示本地枪 → 清零输入和弹簧 → 播放 ADS Timeline |
| ADS Timeline Update | 写 `AimAlpha` → 插值相机 FOV → 更新玻璃 `AimAlpha`、后处理 Blend Weight → 按进度显示红点与软黑边 |
| 本地表现 Tick | 在 `bADS` 为真时计算惯性并设置枪姿态 → 得到新的目镜变换 → 写黑边实际眼位 → 求分划线交点并写圆孔 UV |
| `ExitADS` | 把 `bADS` 和 `AimAlpha` 归零并停止 ADS Timeline → 切回常规相机 → 隐藏枪身和目镜子组件 → 后处理权重归零 → 清空累计输入、角度和角速度 → 恢复常规角色可见性 |

### 7.2 接到自己的动画和武器

1. 在新武器上复用三个参考定义。每把枪保存独立的通光半径、参考眼距和 FOV。动画持稳姿势里采样眼位，先把眼位对到相机，再把同一个校准变换施加到每帧原始手臂和枪身。 镜筒跟活动骨骼走时，把 `OcularRoot` 挂到 Socket，或用更新过的 Socket 变换重放目镜平面。可用 `Compose Transforms(CurrentPose, InvertTransform(EyeInStablePose))` 的思路在相同的相机参照中应用校准。
2. 原型里枪的根随相机。完整动画里可把枪挂到右手，并在求解顺序上先调整右腕及肘的目标位置，再求左手护木握点。左手跟着已经更新的枪做 IK。动作源、校准与惯性各保留自己的层，避免当前帧的校准用摆动后的姿态反复求逆。 [Epic Compose Transforms 的应用顺序](https://dev.epicgames.com/documentation/unreal-engine/BlueprintAPI/Math/Transform/ComposeTransforms)
3. 多人项目里让本地枪、目镜圆盘、分划线和镜外后处理只在拥有该视角的玩家上工作。手持的第三人称枪与网络射击使用项目原有的状态路径。本地重建枪身时，在换枪、死亡和退镜入口关闭呈现。只在销毁或替换旧网格时清掉相关材质引用。
4. 支持分屏、不同镜头投影或相机后效时，从本地玩家最终 View Rect 和投影矩阵导出中心射线。测量准星误差时投影到同一个 View Rect，分别看中心点、目镜圆心和枪口位置。

### 7.3 自己的场景里跑一轮

| 测试 | 通过时看到什么 | 异常先查 |
| --- | --- | --- |
| 对准近墙、远墙后切镜 | 同一个墙角留在画面中心 | 旧相机取样时机、新眼位、控制旋转、碰撞通道 |
| 持稳看镜窗 | 视线垂直穿过目镜，外圈完整，内壁消失 | `Eye` 逆变换、光轴、材质网格空间、圆孔半径 |
| 开关虚化做同机位对比 | 镜内清楚、镜外仍可见但稍软 | 圆盘的 Custom Depth 与 Stencil、后处理权重、深度条件 |
| 临时偏移枪和眼距 | 红点居中，越界刻线裁掉，黑月牙平滑换边 | 视口中心射线、Widget Pivot、实际与标定眼位 |
| 连续右扫左扫后停下 | 目镜在屏幕里反向滞后，枪口支点固定，随后回正 | 本帧增量单位、基础姿态有无累积、旋转顺序 |
| 最后接入后坐、退镜、换枪和双人 PIE | 自己看到完整效果，对方看到正常世界枪，下一次 ADS 正常 | 更新顺序、组件所有权、状态清理 |

## 8. 案例：98k 的参数与实拍

以下来自 TPSCPP 的 UE5.8 实作，可用来对照一个完整项目的取值和画面。

![98k 单相机高倍镜，镜筒和周围场景同时可见](Kar98kScope.png)

| 项目 | 98k 的实际取值 |
| --- | --- |
| 倍率 | 腰射 90° 为基准，`ADSFOV = 18.9375°`，中心附近约 6 倍 |
| 光学参考 | `ADS_Ocular = (16.8021,-1.4528,21.0534) cm`，本地 +X 朝物镜。`ADS_Eye` 在轴后 `17.8021 cm` |
| 枪身裁切 | `kar98k` 槽覆盖为 `MI_Kar98k_Eyepiece`，物理裁切半径 `1.30 cm`，偏眼时进一步缩小孔径 |
| 镜外虚化与黑边 | `PostProcessMaskMesh` 这一片圆盘同时写 Custom Depth 并画透明黑边。虚化材质用 `0 < CustomDepth < 120 cm` 判镜窗，`PeripheralRadius = 2.75` |
| 分划线 | `1024 × 1024` 世界空间 Widget，大小为通光直径的 `0.89`，举枪到 `0.99` 显示 |
| 转向惯性 | 以 `MuzzleFlash` 为支点，最大水平 `0.7°`、垂直 `0.4°`，`120°/s` 满幅，平滑时间 `0.04 s` |

![同机位对比，左侧露出镜筒内壁，右侧用射线裁出可见圆孔](Kar98kEyepieceComparison.jpg)

![同机位下左偏、居中、右偏三种眼位形成的软月牙](Kar98kScopeShadow.jpg)

![扫镜实拍，青圈是会移动的目镜中心，暖色圈是画面中心的分划线红点](Kar98kScopeGuide/sway-gamelevel.jpg)

上图为 GameLevel 客户端 960 × 542 视口。四帧红点都在 `(480,271)`。右扫后的采样帧目镜横坐标约 `417`，左扫时约 `605`，停稳后回到约 `480`。测量可以在自己的项目里复用。把目镜 Socket 和分划线世界位置各做一次 `Project World Location To Screen`，再与玩家视口中心对照。 [战斗进度中的实测](../CombatProgress.md)

项目接入细节集中在这些入口。 [武器系统配置](Weapons.md#98k-单相机高倍镜) · [分划线源图](../../SourceArt/UI/T_Kar98k_Reticle.png) · [切镜对齐](../../Source/TPSCPP/Character/ADSViewTransition.cpp) · [Widget 投影与裁切](../../Source/TPSCPP/Components/ScopeReticleComponent.cpp) · [惯性时间更新](../../Source/TPSCPP/Character/RifleAim.cpp) · [光学校准和绕点 Rig](../../Source/TPSCPP/Animation/RigUnit_RifleAim.cpp)
