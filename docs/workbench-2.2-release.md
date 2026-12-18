# Loom 2.2.0 Windows 发行验收

2026-12-18 发布 [Loom 2.2.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.0)。本轮在隔离的 Windows x64 交互桌面使用普通账户，完成全新安装、从正式 2.1.0 升级、损坏修复和配套回退。公开下载的安装器与通过验收的候选逐字节相同。

[安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.0/Loom-2.2.0-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.0/Loom-2.2.0-windows-x64-setup.exe.sha256) · [发行清单](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.0/platform-release.json) · [安装与回退指南](windows-installer.md)

**升级前请确认插件兼容性。** 2.2.0 使用工作台契约 9。[通用服务 0.2.0](platform-0.2-release.md)和[可选 AI 套件及能力桥](ai-2.2-release.md)在工作台发布后单独验收和分发。仍依赖契约 8 原生插件的用户请继续使用 [2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)，待扩展适配后再升级。安装器没有 Authenticode 签名，请核对摘要。

## 发行输入

三个角色使用已发布的 [Workbench SDK 2.2.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0) 构建，配套 PluginRuntime SDK 1.0.0。逐仓检查插件包、DLL、模块与插件标识、更新来源和发行清单，确认正式发行不可变且下载内容与构建产物一致。下表均为 v2.2.0。

| 预装角色 | 发行提交 | 构建与测试 | 通过 |
| --- | --- | --- | --- |
| [运行日志](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0) | [`038ec1fd`](https://github.com/03PIE-Eve/Loom-Runtime-Logs/commit/038ec1fdc665481a7ddc4b9bf9f8f5c2d0fea877) | [50224732808](https://github.com/03PIE-Eve/Loom-Runtime-Logs/actions/runs/50224732808) | 11/11 |
| [工作区扩展管理器](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.0) | [`3d6cba09`](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/commit/3d6cba09f387a37286335547aec7f1245f1b02ff) | [50224737824](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50224737824) | 7/7 |
| [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.0) | [`7b7c2cd4`](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/7b7c2cd48cf80067be21a731204f059e3aa62f48) | [50224742986](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50224742986) | 193/193 |

[工作台正式候选](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.0)来自 [`ca10a013`](https://github.com/03PIE-Eve/Loom/commit/ca10a013a577ad2cb1b82d0fac4b98b9b32bdd1015fa8841314372b6fb543588)。从三个公开发行页另行下载插件，使用 `prepare-default-plugins.ps1` 复算的发布锁与候选一致。候选作业 [50225860301](https://github.com/03PIE-Eve/Loom/actions/runs/50225860301) 通过 26/26 项必测用例，无跳过。生命周期模型使用 100 个种子，每个种子 1,000 步，各在独立进程重放两次。逐步核对模型与实际结果，两次轨迹摘要相同，收尾保留数均为零。

## 逐项验收

| 项目 | 结果 | 核验内容 |
| --- | --- | --- |
| 全新安装 | 通过 | 默认目录安装后，逐一比对进程加载的三个 DLL 与正式包。保留配置卸载后重装，工作区可重开。另验取消、保留、删除配置，检查草稿和用户导出。 |
| 托管升级 | 通过 | 在中文自选目录从正式 2.1.0 升级至 2.2.0。作业现场核对工作区与用户目录的备份和升级前后摘要。可读出一条启用和一条停用声明，配置及草稿内容不变。 |
| 损坏与修复 | 通过 | 两组均故意损坏桌面插件包，检查器识别并拒绝。重跑同一安装器，恢复原有程序和系统包，复核实际加载的 DLL 和运行结束记录。 |
| 配套回退 | 通过 | 隔离新版数据，旧版检查器以只读方式拒绝未知格式。恢复 2.1.0 宿主、三角色、工作区与用户目录备份，成功重开。三份 DLL 均与基线一致。最终卸载无残留登记。 |

全新安装组共 6 个阶段，升级组共 9 个阶段。下载后复核两份恢复记录、配置、草稿、包清单、进程模块和日志。完整目录摘要由 Windows 作业在现场校验。旧版对未知格式的拒绝发生在[只读预检](runtime-recovery.md#检查顺序与终态)，不能保证任意旧安装器都能阻止直接降级。

## 制品与复核

安装器大小为 14,579,551 字节。升级基线是正式 2.1.0 安装器，SHA-256 为 `977172e211ee524b9f85d41772bcc337fd65d2e4d05dfa397353ad4371be73b8`。通过发布器的离线验证后，使用[仓库上传工作流](https://github.com/03PIE-Eve/Loom/actions/runs/50226938911)将原候选附件交给草稿。正式发行标签、附件、媒体类型、大小和 SHA-256 均已核对。

| 文件 | SHA-256 |
| --- | --- |
| `Loom-2.2.0-windows-x64-setup.exe` | `3d2ef8f119e50674ecf9bd737d60011b93542288e8503755720c9de5f4d12525` |
| `platform-release.json` | `baf1b96b8eb0458524d4559c2268f30dd4b383cec9fa271751aa470204662647` |
| `plugin_runtime_desktop_logs.pluginpkg` | `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb` |
| `plugin_runtime_workspace_extensions.pluginpkg` | `087b49abf169deb353d5299f435b93ad8e8bfde7dc63fb3501b840d9b24a1098` |
| `plugin_runtime_desktop.pluginpkg` | `ce099243bbb3dfebfcd47b4d9a07614be4ef3112b8e718276b9d68c60a19fce9` |
| `release-lock.json` | `6df60e7e883b4c4c5a139a05948fea9b173fb3c7a8b11ee31264940f2256e637` |
| `verification.json` | `71f8f654fb28beb3043d8a9580a6e95ef66216fcb503eb5fd6d60c436007af1f` |
| `fresh-install/evidence/recovery.json` | `da069411d280e9dba9e4d6eb47f8e9d0800477cf0d7ba067485287a1245a3247` |
| `managed-upgrade/evidence/recovery.json` | `acf45dd18322ee3b8db7cc7f2763897c271aa2b66d882e7d26f4a445b16b7b0f` |

复核时从同一候选作业下载 `verified-platform-candidate` 和 `platform-candidate-evidence`。将 `verification.json` 的安装器、角色锁、基线与两组恢复摘要逐项对照，并按[正式候选验收](windows-installer.md#正式候选验收)检查原始报告。Actions 归档有保留期限。

## 未覆盖范围

工作台发布时已验证 45/54 条技术断言，M3-08 另补正式制品复验记录。本批未执行 LLM 测试。发布后的[主线性能比较](runtime-performance.md#契约-9-主线比较)已通过。独立设备连续 24 小时长稳、消费者复核、模型场景及最终双签继续见[发布后补测清单](runtime-release-review.md#发布后补测与复核)。
