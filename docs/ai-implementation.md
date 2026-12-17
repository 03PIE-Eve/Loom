# Loom AI · 工作台契约 8 适配与验收

**2026-12-17 核对**　八个插件已独立发布过。按新契约完成整套验收的插件为 **0 / 8**。目前优先升级构建接口并验证 Materials。通用工作台按 [MK 专项](mk-implementation.md) 单独验收和发布。

## 先选构建基线

| 范围 | 工作台 | PluginRuntime | 业务接口和结果 |
| --- | --- | --- | --- |
| [已发布的八插件组合](ai-1.1.0.md) | 1.1.0，契约 7 | 0.4.0 | AI Contracts 2.10.0 可供该组合使用。旧包只作历史复现 |
| [平台开发目标](sdk-consumer.md) | 2.0.0，契约 8 | 0.5.0 | AI Contracts 和八仓构建仍精确依赖 0.4.0，必须先更新依赖、重建并验收。建议接口包使用新主版本 3.0.0，尚未发布 |

使用与目标工作台相符的独立安装前缀。Windows x64 使用 MSVC、动态 CRT 和 Qt 5.15.2。开发终端分别设置 `PLUGIN_RUNTIME_WORKBENCH_SDK`、`PLUGIN_RUNTIME_QT5152_ROOT` 和 `LOOM_AI_CONTRACTS`，各仓从空构建目录开始。接口包先单独安装，再构建消费者。只改版本字段或重新压缩已有 DLL 不能证明兼容。

## 逐仓顺序

各仓先完成独立构建、安装与停用，再验证业务安全点及回退。依赖尚未就绪的用例记为待验，待组合可用后补跑。每批必须记录提交、SDK、工具链、包摘要、实际运行版本和未通过项。

| 批次 | 交付对象 | 本批验收重点 |
| --- | --- | --- |
| 0 | [AI Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) | 发布前核对 CMake 导出、公开端口、数据布局和多实例隔离。用独立消费者验证，拒绝旧契约及缺少声明的原生包 |
| 1 | Materials | 单独验证首次安装、停用后更新、同代重建、A 换 B、候选失败恢复和重开。接入 Harness 后验证换代时旧授权失效，重新授权后只读一次 |
| 2 | Files | 取消在途读取和队列请求，卸下面板，释放文件句柄与线程。确认旧回调不会写回新视图 |
| 3 | Compaction | 取消压缩保留原文和有效摘要。旧预览作废，停用后仍能短问答 |
| 4 | UI | 按[开始页场景](ai07-start-page-ui.md)反复挂载及卸下 200 次，检查焦点、草稿、附件引用、选中会话和审批，不重复发消息 |
| 5 | Agent | Wuwe 回合、团队和模板工作流在安全点停止。已执行的外部效果不重做，停用后保留直接问答 |
| 6 | Harness | 分别覆盖审批前、工具派发后和回执提交后。校验旧授权失效、调度写锁唯一、定时动作不重复执行 |
| 7 | LLM | 结束或取消模型流，释放连接与回调，恢复设置。网关重新绑定时不重发。用本机 WSL vLLM 和合成消息验收 |
| 8 | Session | 验证历史库写锁交接、任务唯一结算、摘要与原文一致、冷启动恢复以及普通和完全卸载 |
| 9 | [联装与降级](ai-plugin-installation.md) | 本地和在线配套审阅、来源及版本范围、故障回滚。验证基础三包、停用压缩、缺失增强能力和完整组合。按依赖先发配套包，再发入口包 |

## 何时可以在线更新

1. 先证明生命周期和服务归属。当前八仓使用 `Context::inject`。固定服务可评估 [IQtServicePluginV1](../sdk/include/plugin_runtime/module/qt_plugin.hpp)。动态子树由实际根所有者提供 `IReplacementOwner` 重建和恢复计划，缺失时应在停旧实例前拒绝替换。[预检实现](../src/replacement/preflight.cpp)
2. 只使用现有清单格式。`lifecycle` 为字符串，`stateTransfer` 为独立布尔值。`restartOnly` 用于重启更新，`recreate` 只允许同镜像重建。`replaceWhenIdle` 允许申请空闲换版，仍需宿主检查两代包、真实依赖和安全点。
3. 核对忙时取消、超时、换版失败、配置保存中断、重开及跨进程冲突。无关任务和原服务必须持续可用。出现重复发送、丢失草稿或历史、旧授权复用、双写者时停止扩大范围。
4. LLM 和 Agent 含配套声明，不能直接走普通单包在线更新。先验收联装和重启后的实际版本。无法证明安全交接时保留重启方式，不删配套声明来绕过预检。

## 在哪里查证

- [插件边界](ai-architecture.md)与[后续扩展](ai05-extension-backlog.md)分别说明职责和暂缓项。
- [1.1.0 的包摘要与实测](ai-1.1.0.md)和[拆分 PR](ai-plugin-split.md)用于回归选例。旧契约结果不计入本轮验收。
- 早期设计固定在仓库的发行标签，便于追溯[单包 Task Provider 草案](https://github.com/03PIE-Eve/Loom/blob/v2.0.0/docs/ai-task-provider-design.md)、[五插件架构](https://github.com/03PIE-Eve/Loom/blob/v2.0.0/docs/ai-architecture.md)、[AI-05 交付记录](https://github.com/03PIE-Eve/Loom/blob/v2.0.0/docs/ai05-delivery-plan.md)和[完整历史用例](https://github.com/03PIE-Eve/Loom/blob/v2.0.0/docs/ai-implementation.md)。标签固定文档版本，旧用例适用于各自记载的 1.x 环境。
