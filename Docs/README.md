# TPSCPP 项目文档

TPSCPP 是 UE 5.8 第三人称自由死斗项目。玩家从主界面快速匹配或加入指定房间，在准备页选角配装，完成个人死斗后回原房再战。

## 从你要做的事开始

| 我想了解 | 先读 | 接手已有工作 |
| --- | --- | --- |
| 玩家怎样装备、瞄准、开火、换弹和淘汰对手 | [角色与战斗设计](CombatDesign.md) | [战斗进度与双端回归](CombatProgress.md) |
| 为什么 Iris 移动时不像成熟射击游戏那样自然 | [基础移动品质评估与实测](Combat/LocomotionQuality.md) | [战斗进度与后续验证](CombatProgress.md) |
| 玩家怎样开房、加入、计分和重生 | [联机与对局设计](MultiplayerDesign.md) | [联机进度与双机验证](MultiplayerProgress.md) |
| 关卡如何支撑移动、交火和出生 | [GameLevel 白盒概览](../../TPSMAP/Docs/README.md) | [当前白盒与待走测位置](../../TPSMAP/Docs/GameLevel_Progress.md) |

**角色渲染自学。** 想弄懂刘海为什么能露出眉眼，可从 [Iris 眼透教程](Rendering/IrisEyeReveal.md)看模型分层，再跟着材质节点练习深度、模板和透明混合。

**瞄具制作自学。** 跟着 [UE5 单相机高倍镜图文教程](Combat/Kar98kScopeTutorial.md)，可以在自己的工程里搭出视角对齐、内壁裁切、分划线、软黑边和转向惯性。文末附本项目 98k 的参数与实拍。

**第一次运行。** 用 UE 5.8 打开 [TPSCPP.uproject](../TPSCPP.uproject)。游戏启动进入 MainMenu。编辑器仍默认打开 GameLevel，直接 PIE 可做原有战斗回归。要体验正式入口，在编辑器打开 MainMenu 再运行；可从[完整玩家流程](Multiplayer/PlayerFlow.md)查看开局、配装和结算规则。[启动地图配置](../Config/DefaultEngine.ini)

**文档怎么读、怎么更新。** 概览说明玩家经历什么；系统设计页定义玩法规则，按问题链接到相应实现专题；专题提供字段、调用顺序和源码入口。进度页可直接进入，集中记录核对结果、证据和下一项验证。玩法规则变更时先更新对应设计，验证有结果时更新该主题的进度。完整工作区包含同级 TPSMAP 和历史故障目录。

仓库协作与提交约定见[工作区指南](../../AGENTS.md)，过往问题的复现和修复过程见[工作区记录](../../Docs/README.md)。Visual Studio 集成工具随插件提供[独立使用说明](../Plugins/VisualStudioTools/README.md)。
