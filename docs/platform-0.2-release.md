# 五项通用平台服务 0.2.0 发行验收

**服务集 0.2.2 已发布。** [Observability 0.2.1 → 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2) 支持[保留最近 512 条记录的空闲换版](plugin-update-plan.md#229-两代正式包复验)。已加载 0.2.0 的追踪服务首次迁移仍需重开。Permission、Capability、Task、Storage 保留 0.2.0 正式包，已安装时无需更新。下表保留五项迁移时的原始记录。

2026-12-18 发布 [Loom Platform 0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0)。五个可选 Windows x64 服务包均通过 [Loom 2.2.0](workbench-2.2-release.md) 工作台契约 9 验收。按[安装顺序](extensions.md#安装与工作区)选装即可。开发者另用 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0) 重新编译原生消费者。

## 验收结果

| 服务 | 测试入口 | 通过条件与实测结果 |
| --- | --- | --- |
| Permission | `platform.authorization` | 同时提供 Permission 和 Consent。拒绝、撤回、替换参数、冒用主体和重放均无法触发业务。权限服务重挂后旧授权失效 |
| Capability | `platform.no_ai`、`platform.lifecycle`、`platform.optional` | 菜单和脚本分别获批后调用同一导出能力。撤下发布者时目录移除能力，重新发布需重新授权。缺少任务服务时直接调用仍可用 |
| Task | `platform.tasks`、`platform.optional` | 进度与终态匹配，其他实例不能取消。取消完成后没有输出文件，成功提交后不可再取消 |
| Storage | `platform.storage` | 命名空间隔离，修订冲突使整批写入回滚。重挂与新进程读回相同草稿及修订，另一调用方读不到该记录 |
| Observability | `platform.observation` | 开始及终态关联同一操作和主体。停止观察不打断在途调用。重挂和冷启动后记录从空开始，能追踪新导出 |

[Windows 宿主用例](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.2.0/tests/native/acceptance.cpp) `platform.native_export` 在隔离工作区逐包安装，核对模块、插件、服务类型和六个接口。逐包停用后，接口从目录消失，原引用调用失败。文档实例和代次保持不变，未保存草稿仍可编辑。重挂后在导出期间关闭桌面和扩展管理器，已获准的操作仍提交开始时的快照。

正式构建的首次进程为 `6164`，冷启动进程为 `4800`。后者从 SQLite 读取首进程保存的草稿，重新确认并导出，核对文件内容与跟踪记录。五个安装预览摘要均与发布包一致。测试用文档、菜单和脚本不随服务发布。

## 存储版本交叉检查

另在 Linux 用 2.1.0、2.2.0 各自配套的 Core 和开发契约构建两版 Storage。复用两版相同的[存储用例](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.2.0/tests/storage.cpp)，拆成独立进程。两组分别由 0.1.0 和 0.2.0 建库，换另一版读取，再由原版重读。两组中，两个命名空间下三条记录的原始字节与修订均保持不变，SQLite 完整性检查通过，读取前后数据库文件的 SHA-256 未变。该检查只覆盖测试数据和存储实现。

## 构建与复查

- 依赖 [Loom v2.2.0](https://github.com/03PIE-Eve/Loom/tree/v2.2.0) [`ca10a013`](https://github.com/03PIE-Eve/Loom/commit/ca10a013a577ad2cb1b82d0fac4b98b9b32bdd1015fa8841314372b6fb543588)，三个预装角色固定为[工作台发行记录中的 2.2.0 提交](workbench-2.2-release.md#发行输入)。Windows 最小配置使用[正式 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0)。原生验收从这些提交重建宿主、SDK 和配套角色，以同版 SDK 构建并运行五个包。使用 Qt 5.15.2、MSVC x64 动态 CRT 和 SQLite 3.51.1。
- [契约包 PR #4](https://github.com/03PIE-Eve/Loom-Platform-Contracts/pull/4) 合入 [`65e25a36`](https://github.com/03PIE-Eve/Loom-Platform-Contracts/commit/65e25a36aeb5c1dd747aa2750e38ec38f69a4a16)。[安装包与外部消费验收](https://github.com/03PIE-Eve/Loom-Platform-Contracts/actions/runs/50231281841) 通过。公开头文件和接口主版本 1 保持不变。新版要求 PluginRuntime 1.0.0。在配置阶段，新契约包拒绝旧 Core 0.5.0，新服务拒绝旧契约包 1.1.0。
- [服务 PR #5](https://github.com/03PIE-Eve/Loom-Platform/pull/5) 合入 [`885ae4c4`](https://github.com/03PIE-Eve/Loom-Platform/commit/885ae4c4195261e387749bf367d565821c1b9438)。PR 验收 [50231197625](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50231197625)、主线回归 [50232570552](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50232570552) 和发行构建 [50232584396](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50232584396) 均通过。Linux 全量 7/7、Windows 无存储配置 6/6、Windows 原生构建 7/7 和双进程验收 1/1。另用发布的开发契约在 Linux 运行 ASan、UBSan 和泄漏检测，7/7 通过。
- 从发行构建下载 `platform-services-windows-x64` 与 `native-test-results`，核对 `services.xml` 和 `export.xml`。比对每个 `.pluginpkg` 的包声明、模块版本、DLL 摘要、Qt 工厂元数据和宿主回执。五个包均声明工作台 2.2.0、契约 9、SDK 1.0.0 和 Context ABI 2。发布沿用通过测试的原包，公开附件与候选逐字节相同。Actions 归档有保留期限。

## 正式附件

| 文件 | SHA-256 |
| --- | --- |
| [Loom-Platform-Contracts-1.2.0.zip](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/download/v1.2.0/Loom-Platform-Contracts-1.2.0.zip) | `df19ea5a0f70bc499f25472c5eb5d41c91cb32ecbfdf55b84697365cb786e652` |
| [SHA256SUMS](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.0/SHA256SUMS) | `536fa7c7e6d27958cbd1f41d89ec992cbd7fa199bebda9fb5ffdf7bf7defd675` |
| [loom_platform_capability.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.0/loom_platform_capability.pluginpkg) | `25b4bc9c3f1dffda139e15b4cbc3d5d9b1acb6181e83a18ae6ba84c9db74ea4d` |
| [loom_platform_observability.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.0/loom_platform_observability.pluginpkg) | `6f11090753fb19fb2333909d1af7f012257c31f8dea2078a9439b9112350a530` |
| [loom_platform_permission.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.0/loom_platform_permission.pluginpkg) | `146145d18fbd459ea6980da9f8ed665229ab471d730fa66d684a22936f87d184` |
| [loom_platform_storage.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.0/loom_platform_storage.pluginpkg) | `71df0c7bc9c78339655a43e822259b09a34b8dd0ad21acd8927b9a2e838d89fa` |
| [loom_platform_task.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.0/loom_platform_task.pluginpkg) | `33a2e81b537bdfe39b3732659c6669e80359726d1a19b6a69db7d8398d9428fe` |

## 适用范围

本轮验证独立服务包和无 AI 业务路径。工作台安装器保持 2.2.0，未做跨契约的在线状态转移或旧工作区原地迁移验收。升级前请[备份工作区和用户数据](windows-installer.md#从-210-升级)。仍依赖契约 8 的 AI 套件、能力桥或其他原生插件时，请保留 Loom 2.1.0 与 Platform 0.1.0。LLM 相关测试继续暂缓。
