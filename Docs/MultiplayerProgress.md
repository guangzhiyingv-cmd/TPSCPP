# 联机与对局进度

## 正式房间流程

游戏默认打开 MainMenu。快速匹配、列表和房间号从同一页进入，成员名单位于准备页左下方。正式房间在 GameLevel 中运行，个人可以继续配装，已准备的玩家按房间规则出生。主菜单与准备页各有自己的 Iris 展示场景。[玩家流程](Multiplayer/PlayerFlow.md) · [主菜单地图](../Content/Maps/MainMenu.umap)

| 调整什么 | 位置 |
| --- | --- |
| 角色、专属技能、主副武器与投掷物池 | 在 [DefaultGame.ini](../Config/DefaultGame.ini) 的 `/Script/TPSCPP.RoomRules` 段配置。角色条目指定 Pawn 类和两个 GAS 技能，装备池由角色共享。Iris 当前只有角色与持枪预览，两个专属技能待配置。投掷物可选一枚手雷或空槽。 |
| 人数、倒计时、重生与胜负 | [房间参数](../Source/TPSCPP/Flow/RoomRules.h)可在同一配置段覆盖。复活时由服务器发放所选武器，结算保存全员名次并清除下一局的就绪状态。 |
| 搜索、邀请、私人房准入 | [会话入口](../Source/TPSCPP/Flow/RoomDirectory.cpp)筛选公开池或按完整房间号查找，私人房另在服务器连接入口核验房间号。Steam 好友邀请从房间成员面板打开。 |
| 回归 | UE Automation 中运行 `TPSCPP.PIE.RoomRound.Private` 和 `TPSCPP.PIE.RoomRound.Public`，分别建立同进程双人和三人监听 PIE。[测试源码](../Source/TPSCPP/Tests/RoomFlowTest.cpp) |

**2026-12-02 本机验证。** UE 5.8 编辑器目标编译通过。以下是实际运行结果。

| 验证环境 | 通过的场景 |
| --- | --- |
| MainMenu，NULL 联机服务 | 从主界面执行快速匹配，未找到对局时自动建公开房；创建者进入 GameLevel 准备页。[主界面实拍](Multiplayer/Media/MainMenu-PIE.png) · [准备页实拍](Multiplayer/Media/Preparation-PIE.png) |
| 双人私人房，监听 PIE | 客户端取消就绪撤销 3 秒倒计时。阵亡后编辑超过 3 秒仍可选择 98k，确认后带新枪出生；沿用配置则自动重生，能切到备用手枪。下局对手退出时房主回准备页。 |
| 三人公开房，监听 PIE | 两人准备启动 10 秒倒计时，就绪人数不足会撤销。第三名玩家能在开赛后确认上场。结算后同房再开，已有配置保留，得分和就绪状态清零。 |
| 胜负边界 | 回归用例将攻击者设到 27 分，再通过三次实际淘汰到达 30 分。公开房第二局将测试实例时限缩到 2 秒，核对到时结算和全员零杀同分。正式时限为 600 秒。 |
| 两个独立 UE 进程，本机 LAN | 一个进程创建私人房，另一个使用生成的房间号查找并连接，服务端通过房间号校验，双端在同一房间看到两名成员。 |

Steam 两台机器、不同账号的好友邀请、冷启动接受邀请及真实网络延迟排序仍待实测。

## 旧入口的验证基线

截至 2026-11-24，已按[联机与对局设计](MultiplayerDesign.md)核对工作区内的菜单、会话子系统、两个 GameMode、PlayerState、GameState 和控制器。建房到结算重开的代码路径均已存在。本次为文档回填，以下运行场景待实测。

排查接入问题先查[会话回调与地图切换](Multiplayer/Sessions.md)；双方已在对战图时查[比赛计时、HUD 与重生](Multiplayer/Match.md)。

| 从哪里接手 | 当前落点 | 如何判定通过 |
| --- | --- | --- |
| GameLevel 双人 PIE | 以 Play As Listen Server、2 名玩家直接进入对战图。有效人数门槛和时长取自该图使用的 GameMode。 | 两个窗口依次显示热身、比赛、结算。轮流由主机和客户端完成击杀，核对双方得分、死亡数、5 秒后重生、结算领先者及下一局的初始状态。 |
| 中途加入与离开 | 对战 GameMode 的 `PostLogin` 单独处理三个阶段。 | 分别在热身启动后、比赛中、结算时加入；新玩家应看到当前阶段和剩余时间。热身开始后有人退出，检查剩余玩家继续倒计时。 |
| Steam 双机联调 | 从 Lobby 检查 `WBP_Menu`，两台机器用不同 Steam 账号运行相同构建。默认启动图会直达 GameLevel。 | 一端 Host，另一端 Join。记录是否找到目标房间、解析地址、进入同一大厅、达人数切图，并完成一局。PIE 直连只覆盖对战路径。 |

**中途加入的判定示例。** 在主机已开始比赛、房间还有空位时加入一名来宾，记录主机的比赛剩余时间。来宾应进入对战面板；等本地收到比赛起点和时长后，倒计时应跟随同一局继续。若来宾显示整局初始时长，先看 `PostLogin` 补发的阶段数据；若双方都还在大厅，回到大厅人数和地图切换检查。

**失败定位。** 仅显示“Joined session”时，继续查看连接地址解析和客户端切图日志。能进大厅却未切图，检查大厅 GameMode 的人数门槛。Lobby 地图资产引用旧路径 `/Game/Blueprints/BP_LobbyGameMode`，该处的 ObjectRedirector 指向 `GameModes` 目录下的实际蓝图。已在 GameLevel 却一直显示热身，检查对战 GameMode 的人数门槛、PlayerState 阶段时间和控制器读取的比赛状态。[菜单回调](../Plugins/MultiplayerSessions/Source/MultiplayerSessions/Private/Menu.cpp) · [大厅 GameMode 蓝图](../Content/Blueprints/GameModes/BP_LobbyGameMode.uasset) · [对战 GameMode 蓝图](../Content/Blueprints/GameModes/BP_ThirdPersonGameMode.uasset)

**验证记录。** 本次核对了默认地图、Steam 配置，以及 Lobby 和 GameLevel 资产中的菜单或 GameMode 引用。当时的旧入口以手动测试为主。本节保留旧入口的核对记录。正式房间的 PIE 结果与跨机器待测项见上方。
