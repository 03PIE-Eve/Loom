# Loom 2.2.0 · AI 套件与能力桥的契约 9 验收

**2026-12-18 · 已正式发布。** 八个 AI 插件和一个可选能力桥分仓发布，均适配契约 9。工作台安装器和三个预装角色保持 [2.2.0](workbench-2.2-release.md)。该批次未运行模型。[2.1.0 的 A01–B06 实测](ai-p2-acceptance.md)只作历史对照。

**2026-12-31 更新。** [Session 0.14.2 与 UI 0.14.6](ai-session-0.14.2-release.md) 已在 2.2.11 工作台复验。使用扩展管理器更新即可，已加载的插件需重启。当前[安装步骤](ai-plugin-installation.md#在工作台-2211-安装)与下方历史批次分开记录。

**2026-12-26 更新。** [Loom AI UI 0.14.5](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.5) 调整侧栏与会话布局。已加载 UI 的工作台须[退出并重开](ai-plugin-installation.md#在工作台-2210-安装)。[增量记录](workbench-2.2.10-release.md#ui-0145-增量复验)使用 2.2.10 的运行库。

**2026-12-26 更新。** [Materials 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.1)、[Tool Files 0.10.2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.2) 和 [Compaction 0.6.2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.2) 沿用工作台契约 9。[Loom 2.2.9 正式包换版](plugin-update-plan.md#229-两代正式包复验)已通过。[安装说明](ai-plugin-installation.md#在工作台-229-安装)列出已加载早期版本的重开条件。各批次的模型与离线测试分别记录。

[Agent #22](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/22) 仅调整 Windows 测试夹具。清理用例在本机用 NTFS 目录联接检查外部目录保护，创建目录符号链接时因系统错误 1314 跳过该子场景。[Windows 严格作业](https://github.com/03PIE-Eve/Loom-AI-Agent/actions/runs/51895788622/job/160447517526)另行通过。Agent 正式包未换版。

**2026-12-22 更新。** [UI 0.14.4](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.4) 修复同一会话重挂桌面时未发送文字丢失。已装用户保留 LLM 1.6.0 和 Session 0.14.0。参见[2.2.8 安装说明](ai-plugin-installation.md#在工作台-228-安装)和[2.2.8 的真实模型及业务复验](ai9-2.2.8-results.md)。

**2026-12-21 更新。** [Tool Files 0.10.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.1) 和 [Compaction 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.1) 独立发布。首次从已加载的旧版本迁移须重开。相关[Windows 离线验收](idle-service-updates.md)覆盖同进程换版和恢复。下方首次迁移的表格与摘要保留。

**2026-12-20 更新。** [Materials 0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0) 配合 [Loom 2.2.5](workbench-2.2.5-release.md) 支持空闲热更新。下表保留契约 9 首轮的 0.5.0 包和对应验收结论。当前版本见[安装指南](ai-plugin-installation.md)。

## 构建和运行依赖

[Workbench SDK 2.2.0](runtime-release-review.md#正式-sdk-制品) 的 Qt 上下文 ABI 升至 2。只改包内契约号会留下旧 DLL 布局。各仓改用 PluginRuntime 1.0.0 和 AI Contracts 3.2.0 的精确版本，从安装树重新编译，去掉对 PluginRuntime 0.5.0 和工作台契约 8 的查找。保留既有插件身份、数据归属及服务边界，九个包均采用 `restartOnly`、`stateTransfer=false`。

只有能力桥还要引入 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0)。运行时按业务需要配套 [Platform 0.2.0](platform-0.2-release.md)。普通问答无需安装桥或通用服务。两份开发契约均不占用插件实例。

## 逐仓核对

AI Contracts 与九个插件的构建工程均拒绝旧版 PluginRuntime 0.5.0。单独传入错误工作台版本或错误契约号时，AI Contracts 均拒绝配置。同一检查接受 2.2.0 正式 SDK 的版本声明。

| 正式版本 | 本轮核对重点 | 验收记录 | Windows x64 插件包 SHA-256 |
| --- | --- | --- | --- |
| [AI Contracts 3.2.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v3.2.0) | 安装后导入目标、撤下服务与旧引用失效 | [#13](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/13) · [3f30adb71](https://github.com/03PIE-Eve/Loom-AI-Contracts/commit/3f30adb71339e13ea187e347de3cace7087556d8) · [安装消费与可选端口 2/2](https://github.com/03PIE-Eve/Loom-AI-Contracts/actions/runs/50245293981) | 仅开发接口 |
| [UI 0.14.0](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.0) | 对话视图、历史检索和可选服务绑定 | [#14](https://github.com/03PIE-Eve/Loom-AI-UI/pull/14) · [e6e4f5c27](https://github.com/03PIE-Eve/Loom-AI-UI/commit/e6e4f5c27e9b23e1ccd9fbc01769bd8566c63007) · [离线 19/19](https://github.com/03PIE-Eve/Loom-AI-UI/actions/runs/50246791882) | `aeffdeb8208d61ec6e41a540b0548abd09db9428710b8cc891e28ff352a22dd9` |
| [Session 0.14.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.14.0) | 历史检索、工作区审阅和平台调用范围 | [#16](https://github.com/03PIE-Eve/Loom-AI-Session/pull/16) · [a6e3bb37d](https://github.com/03PIE-Eve/Loom-AI-Session/commit/a6e3bb37d6a3ceec74f516366f4b4e3b772ff9fa) · [离线 9/9](https://github.com/03PIE-Eve/Loom-AI-Session/actions/runs/50246357503) | `0ff258b796d7d70771a59c3abaf6b5676139294ef9e9754e58ad9f39f4d7914b` |
| [Compaction 0.6.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.0) | 仅构建与制品，计量和摘要生成暂缓 | [#4](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/4) · [4f415beac](https://github.com/03PIE-Eve/Loom-AI-Compaction/commit/4f415beacc49bc891e59705cf40b9d582f17f518) · [构建和包检查](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/50246078566) | `ed3f0471e13719f806078193f5ad922e2e63cda52a971aa6c30c38c3384cb2b8` |
| [Harness 0.18.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.18.0) | 动作派发、执行边界和回执 | [#14](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/14) · [4d2a2d7b3](https://github.com/03PIE-Eve/Loom-AI-Harness/commit/4d2a2d7b32c5954002d149c16b2b59481be8599d) · [离线 8/8](https://github.com/03PIE-Eve/Loom-AI-Harness/actions/runs/50246233449) | `670ca73e439e73945c7b806f17957efca3278520b4f1369b1b8292cf542e2210` |
| [Materials 0.5.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.5.0) | 授权快照与读取范围 | [#6](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/6) · [76cf85e6f](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/76cf85e6f505f0b55e21278cbe75daa8b64ed421) · [离线 1/1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50246078778) | `13f9a18e25ed8c942e59760a4085c2ad6d370a9ed509643d79187d8f1e09f875` |
| [Files 0.10.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.0) | 工作区边界、只读工具和文件面板 | [#6](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/6) · [7604ed0af](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/commit/7604ed0afd3ad2f563340a0e17f5a2f42235c7cf) · [离线 7/7](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50246920315) | `667786dc4463af24d232a6ab8936adf7b217df37d247d88f271143649c053924` |
| [LLM 1.6.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.6.0) | 仅构建与制品，核对 UI、Session 和可选 Compaction 的配套范围 | [#65](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/65) · [b2c96468e](https://github.com/03PIE-Eve/Loom-AI-LLM/commit/b2c96468e3d695c0e0b018c422364713d98a36fe) · [构建和包检查](https://github.com/03PIE-Eve/Loom-AI-LLM/actions/runs/50246357196) | `aa4f6d583aad523fab9383eb3b8708261f6c4f9218f82b7c2a99c670ff6caeb7` |
| [Agent 0.26.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.26.0) | 生命周期、清理及 Harness 的必需配套 | [#21](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/21) · [315a3dd4f](https://github.com/03PIE-Eve/Loom-AI-Agent/commit/315a3dd4f8836ba12ee458dcb313dbb235da6d91) · [离线 2/2](https://github.com/03PIE-Eve/Loom-AI-Agent/actions/runs/50246585714) | `7700dce63b66a867d462a328fc8fa2ce12672770da7b0c3c772ff7523ae0ac21` |
| [Capability Bridge 0.2.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.2.0) | 两套契约、能力筛选、参数校验和授权边界 | [#2](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/pull/2) · [76d7acf86](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/commit/76d7acf86085d90cb0f93bd9d9d67bc303b024b8) · [离线 5/5](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/actions/runs/50246123101) | `f6e08e2fd4718fe674bff9f1440df1258df1046e7f46037ab7a633e9132a99aa` |

## 非模型验收

- Windows x64 发行作业使用 [SDK 2.2.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0)、MSVC 19.44.35222.0、Qt 5.15.2 和动态 CRT。开发契约通过 2 项测试，七个插件通过 51 项离线检查。LLM 与 Compaction 完成构建和包检查，不计入离线单测数。
- [宿主装配验收](https://github.com/03PIE-Eve/Loom-AI-LLM/actions/runs/50247544741)使用三个预装角色和七个同批正式包。LLM 候选与最终发行包逐字节一致。最小组合、常规安装与启停、材料授权、无效包拒绝和隔离卸载共 5/5 通过。无效包覆盖旧契约、缺声明、配套版本和来源错误。未传入模型参数，未进行推理。卸载测试在隔离目录中使用内存替身构造数据，不安装模型网关。能力桥由独立的五个离线用例覆盖，未执行带模型的业务调用。
- 逐一重新下载公开版本的九份归档和九份发行清单，均与验收制品逐字节一致。核对 DLL 内嵌的 Qt 工厂、上下文 ABI、SDK、位数和工具链。对归档及配套审计程序构造 83 个错误输入，全部拒绝。这些负例与宿主安装用例分开计数。
- Session 和 UI 分别纳入 [Session #15](https://github.com/03PIE-Eve/Loom-AI-Session/pull/15) 和 [UI #13](https://github.com/03PIE-Eve/Loom-AI-UI/pull/13) 的可选服务迁移。两仓使用同版安装 SDK 构建，M1-08 的模型交互复验仍待完成。

## 如何复核

各仓的 `release-artifacts.yml` 调用[共享 Windows 工作流](https://github.com/03PIE-Eve/Loom-AI-Contracts/blob/v3.2.0/.github/workflows/windows.yml)，产出包和发行清单。使用表中对应的主线提交和作业编号复查。需要重现宿主装配时，按[输入检查](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.6.0/tests/integration/installed_inputs.py)准备制品。该工作流只接受当前主线同一提交的成功候选，保留输入摘要和 CTest 回执。

## 验收边界和补测

- 按仓核对源码提交和构建记录。有离线测试的仓库从 `offline-tests` 读取 `offline.xml`，LLM 和 Compaction 只核对构建与制品。从 `plugin-release-assets` 逐包比对 `plugin-release.json`、归档 SHA-256、`package.json` 的工作台版本与契约、`module.json` 的身份与 DLL 摘要。使用[安装矩阵](ai-plugin-installation.md)复核配套来源及版本范围。
- 另行安排[模型与组合验收](ai-acceptance.md)。记录实际模型环境及使用的九包版本，分开验证短问答、压缩、取消与重开、工具授权、业务执行和结果分享。当前没有契约 9 的 LLM 实测结论，仍保留 [PluginRuntime 补测项](runtime-release-review.md#发布后补测与复核)。
- [工作台安装与回退验收](workbench-2.2-release.md)覆盖宿主和三角色。旧工作区、外部历史库和未完成的 AI 动作须分开核对。跨契约操作按[备份和恢复说明](ai-plugin-installation.md#从-210-迁移与回退)进行。
