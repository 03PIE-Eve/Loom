# MK · 微内核与插件生命周期进度

**本页保留 Loom 2.1.0 的专项记录。** 常驻宿主统一处理七类工作区操作。新版工作台和通用服务分别见 [Loom 2.2.0 发行验收](workbench-2.2-release.md)和 [Platform 0.2.0 逐项验收](platform-0.2-release.md)。

[项目总计划（P0–P3）](roadmap.md) · [正式版安装](windows-installer.md) · [源码构建与测试](independent-host.md) · [P2 实施记录](ai-implementation.md)

## 使用哪一版

| 使用场景 | 能做什么 | 需要留意 |
| --- | --- | --- |
| [2.1.0 正式安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0) | 关闭桌面后宿主继续运行，可从托盘或恢复窗口重新挂载桌面。扩展管理器提供[重建和恢复](extensions.md#重建与恢复) | 工作台契约仍为 8。三个预装角色使用 2.1.0 配套包 |
| [通用服务 0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0) | 权限、能力、任务、存储和观测服务可独立安装 | 需要 2.1.0。开发时使用 [Platform Contracts 1.1.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.1.0)，运行时不需要 AI |
| [八个 AI 插件](ai-architecture.md) | 已在 2.1.0 按契约 8 重建，另有可选桥 | [无桥与有桥组合](ai-p2-acceptance.md)均已验收，不随工作台预装 |

## 专项状态

| 工作项 | 已完成 | 剩余工作或边界 |
| --- | --- | --- |
| MK-01 源码审计与试验 | [A01–A09 隔离验证](mk-a-report.md)及[架构决策](adr/0004-independent-host.md) | 早期实验仅用来解释选型 |
| MK-02 宿主与内核 | 宿主持有工作区、目录、调度及退出保护，桌面可独立离开 | 显式退出宿主才关闭内核 |
| MK-03 生命周期 | [七类操作](adr/0009-workspace-lifecycle.md)已发布，[四仓联调](https://github.com/03PIE-Eve/Loom/actions/runs/49980007889)通过 235 项 | 取消正在等待的操作后，按宿主回执核对结果 |
| MK-04 依赖与恢复 | 等待依赖、预览影响、按选择恢复失败实例 | 动态子树仍须由实际所有者证明能重建及恢复 |
| MK-05 资源退役 | 已验证同镜像反复启停、驻留容量和失败保留 | Qt 映像可继续驻留。长时运行需对照[内存基线](p1-memory.md) |
| MK-06 模块换代 | 单包切换、取消、失败回退及安装中断恢复已有自动化验证 | 配套安装不提供整组在线换版 |
| MK-07 预装角色 | 同一宿主可卸下并恢复桌面、管理器、日志 | 恢复原桌面与换用另一桌面分别处理。切换桌面或语言仍需重启 |
| MK-08 SDK | [Workbench SDK 2.1.0](sdk-consumer.md)、PluginRuntime 0.5.0、工作台契约 8 已发布 | 宿主私有服务按对应源码版本构建 |
| MK-09 业务插件 | 三个预装角色已适配，独立业务样例通过源码验证 | [P2 分批验收](ai-acceptance.md)已覆盖八插件独立运行与可选平台能力桥 |
| MK-10 综合验收 | [2.1.0 发行验收](independent-host.md#210-发行验收)已覆盖全新安装和从 2.0.0 升级 | 同一制品连续 24 小时组合运行待补验 |

## 2.1.0 发布后补验

使用与发行清单摘要一致的安装器和三个预装包，在同一 Windows 宿主中连续运行 24 小时。让普通业务持续工作，交替停用和恢复桌面、日志与管理器。

- 记录 PID、实例代次、内存、线程、句柄、窗口、QObject 和模块驻留，区分正常驻留和失败保留。
- 核对重挂后的日志序号、业务进度和回执。若持续增长或重复执行无法解释，暂停后续发布并排查。

旧立项方案可在[发行标签的原始分期](https://github.com/03PIE-Eve/Loom/blob/v2.0.0/docs/mk-implementation.md)回查。实施顺序以本页和 [ADR-0009](adr/0009-workspace-lifecycle.md) 为准。
