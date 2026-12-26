# Loom 2.2.10 发行与验收

2026-12-26 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [总计划](roadmap.md) · [升级与回退](windows-installer.md#从-229-升级)

[完整安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.10/Loom-2.2.10-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.10/Loom-2.2.10-windows-x64-setup.exe.sha256) · [开发包](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.10/Workbench-SDK-2.2.10-windows-x64.zip) · [简体中文配套版本](#独立桌面与语言包)

## 这次升级的范围

[工作台和 SDK](https://github.com/03PIE-Eve/Loom/commit/d3bc0758848efe561b7b940d1b16e1e3208f1c1df780207a9d7db99067fe4b4e)来自同一提交。工作台与长稳探针通过同一份[应用清单](../app/plugin_workbench/workbench.manifest)申请 Windows 分段堆，影响同一进程内加载的插件。两个程序均以调用者权限运行，检查工具和更新器保持原设置。详见[分配方式与代价](adr/0017-workbench-heap.md)。

安装器沿用 Ela 桌面 2.2.9、工作区扩展管理器 2.2.2 和运行日志 2.2.0。对比 [2.2.9](workbench-2.2.9-release.md) 的安装副本，`system` 目录仅更新 `startup/CHANGELOG.md`，其余 22 个文件逐一相同。已安装的契约 9 插件可保留。开发包里的[消费指南](sdk-consumer.md)已指向同版下载。

**长稳结论仍待复测。** [2.2.9 两轮强化](runtime-soak-plan.md#229-第二轮强化)均未通过。分段堆在[等间隔诊断](runtime-soak-plan.md#229-分钟间隔堆对照)中通过趋势检查。[本次公开包](runtime-soak-plan.md#2210-实机记录)完成了实机预检和短演练。五小时强化与正式采集按[本轮排期](roadmap.md#后续专项)暂缓，正式计量为零。

## 安装后手验

1. 安装器未做 Authenticode 签名。先核对下方摘要，保存未发送内容，备份工作区、设置和插件数据，保留上一版安装器。从托盘完全退出 Loom 后覆盖安装。
2. 在 **帮助 → 关于 Loom** 确认工作台版本为 2.2.10，检查原工作区的扩展、启用状态和配置。AI 功能和语言包单独安装。
3. 修复预装包可重跑同版安装器。如需回退，另存升级后新增的数据，保留配置卸载，再安装 2.2.9 并恢复对应备份。直接覆盖降级会被阻止。

## 同批验证

| 验收 | 结果 |
| --- | --- |
| [主线](https://github.com/03PIE-Eve/Loom/actions/runs/51911652522) | GCC 与 MSVC 各 513/513，独立消费 1/1。内存检查 467 项正常结束，46 个故障注入场景与预期一致 |
| [SDK](https://github.com/03PIE-Eve/Loom/actions/runs/51912423953) | 73/73。复核 75 个头文件、27 个导出目标和 3 个 DLL。对比 2.2.9 的 DLL 导出名与序号，详见 [SDK 复核](runtime-release-review.md#workbench-sdk-2210) |
| [三角色源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/51912374032) | 桌面 251、管理器 8、日志 11、宿主 28，合计 298/298。Qt 容量 1/1 单列。启动故障、取消恢复及恢复失败各验证 100 次 |
| [正式安装器候选](https://github.com/03PIE-Eve/Loom/actions/runs/51916665302) | 一次性 Windows 普通账户下 27/27。全新安装流程 6/6，2.2.9 托管升级流程 9/9。覆盖保留数据、拒绝损坏包、修复重开、卸载及回退 |
| [Linux 回放](https://github.com/03PIE-Eve/Loom/actions/runs/51912273867) 与 Windows 候选 | 两端输入相同，每端 100 组 × 1,000 步，各跑两次，同平台两次轨迹摘要相符 |
| [已发布插件换版](plugin-update-plan.md#2210-四包回归) | 本机使用公开安装包的运行库与三个预装角色，单包复测 81 个进程，11 插件联装复测 24 种顺序、72 个进程 |

源码联装按[角色 SDK 锁](../tools/extension-sdks.json)分别构建。升级演练中的 2.2.11 仅作测试。正式工作台的安装和恢复记录来自上表的候选作业。实机演练和热更新测试均使用隔离目录，未覆盖日常安装。

## 离线业务联装

用同一批 14 个可选原生包（含 UI 0.14.4）和三个预装角色，分别在公开 SDK 和正式安装器的运行库上执行[开始页与 AI 用例](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/17569e775a038b018004bbd045340bb76483f74c/tests/integration)和[能力桥用例](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/tree/6fb9994f611a5d8067e43091bcfc7910a4f570b7/tests/installed)。各用例按需安装子集。两组运行相同的 32 个用例，模型由本机测试服务模拟。[真实 vLLM 结果](ai9-2.2.8-results.md)仍归入 2.2.8。

| 运行库来源 | 开始页与 AI | 能力桥 | 跳过 |
| --- | ---: | ---: | ---: |
| Workbench SDK 2.2.10 | 17/17 | 15/15 | 0 |
| Loom 2.2.10 安装器 | 17/17 | 15/15 | 0 |

仅在隔离测试工程中固定工作台 2.2.10、开发包摘要和对应运行库。沿用 AI Contracts 3.2.0 头文件，未修改插件仓或正式附件。两组分别抽查两个测试进程实际加载的三个 Runtime DLL 与三个 Qt DLL，路径和摘要均与各组输入相符。

覆盖基础问答、缺少压缩时启动、会话检索、任务恢复、授权与撤销、导出及异常退出后的回执处理。卸载用例在临时用户目录验证普通卸载保留 UI 偏好，完全卸载后 UI 和 Session 恢复默认值，托管和指定目录里的测试历史、Agent 检查点与任务记录、Harness 数据均清除。Files 移除当前工作区实例并保留源文件。锁定 UI 文件触发清理失败时，两份工作区配置均已恢复。整个平台的卸载见上表安装器作业。

- SDK 组首次向卸载用例提供全部 14 个可选包，入口拒绝了多余输入。改用指定的 6 个包后通过。
- 安装器组的隔离子进程未继承测试用的 Qt 插件路径，两次达到 24 秒超时。仅在测试程序旁提供 Qt 5.15.2 的 `qoffscreen.dll`，单项用时 10.26 秒，全组中用时 10.75 秒。未更改超时上限和断言。

本地复核包 `Loom-2.2.10-integration-review.zip` 的 SHA-256 为 `5f60426ab90b31f881ecea60e4196432df22f0e133642716ab62896c98892fb4`，含初测、复测、进程模块记录、原始报告摘要和校验脚本。

## UI 0.14.5 增量复验

[UI 0.14.5](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.5) 通过 [构建](https://github.com/03PIE-Eve/Loom-AI-UI/actions/runs/51920707407)和[交接](https://github.com/03PIE-Eve/Loom-AI-UI/actions/runs/51921691432)后独立发布。标签对应 [UI #19](https://github.com/03PIE-Eve/Loom-AI-UI/pull/19)。[侧栏与会话列](start-page-v83-conversation.md#会话列与侧栏)随可用空间对齐。[安装与校验](ai-plugin-installation.md#在工作台-2210-安装)使用公开插件包。该包构建时使用 SDK 2.2.8，工作台契约为 9。

- **源码测试。** 在上述 2.2.10 SDK 环境按 UI 仓的 `msvc-release` 预设另行编译，20/20 通过。含会话列边界、滚动条、桌面重挂与历史搜索。使用 Qt 离屏驱动，未折算成实体跨屏验收。
- **正式包联装。** 固定 2.2.10 安装器的运行库，上批 17 个原生包只替换 UI。复核公开包中 DLL 的 SHA-256 为 `8b921bedb5fd7ce48be062a41a3e46e0602d471cb6fc84ea96112d08cc6b5df9`。本机模拟模型，首轮同时跑两组，通过 16/17 和 14/15。短目录下依次整组复跑，开始页与 AI 17/17、能力桥 15/15，均无跳过。
- **重启升级。** 在两个临时工作区分别用两个进程验证 0.14.4 到 0.14.5。重启前旧版运行、新版待生效，重启后仅 UI 切到新版。详见 [HOT-09](plugin-update-plan.md#已加载后重启)。

### 首轮异常与复测边界

1. `start.diagnostics` 在深层临时用户目录中未出现会话入口。固定 Session 0.14.0，对照 UI 0.14.4 和 0.14.5，两版均在长目录下失败，在短目录下通过。另用 0.14.5 检查默认历史库，路径长 242 个字符的样本中两个工作区可独立写入和重开，253 个字符时留下空文件，两个不同的 264 字符样本均只创建目录。长度包含文件名。本机样本不代表通用上限。长路径故障仍待处理。
2. `platform.export-late` 首轮未在抽屉看到 50% 进度。两版 UI 各用两种临时目录单独复测，四次都通过。整组复跑确认 Session 和抽屉均收到 50%，导出只提交一次。初次失败原因未定，保留原始失败记录和原断言。

本地复核包 `Loom-2.2.10-UI-0.14.5-review.zip` 的 SHA-256 为 `dbee965f1e769772e2dee47673c87884e255b1f3ec3b89bc73b11aa792aac28c`。含源码测试、首轮和复跑报告、两次升级、八份单项对照、历史库创建观测及校验脚本。

## 独立桌面与语言包

**先核对正在运行的桌面。** 工作台 2.2.10 安装器内置 Ela 2.2.9。此后独立发布的 [Ela 2.2.10](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.10) 和 [简体中文 1.0.5](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.5) 保持工作台契约 9。工作台原安装器和 SDK 的内容均未变化。

| 实际桌面 | 建议的简体中文包 | 桌面英文消息与匹配译文 | 使用另一版语言包时 |
| --- | --- | ---: | --- |
| 内置 Ela 2.2.9 | [简体中文 1.0.4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.4) | 813/813 | 1.0.5 缺少原布局开关 `extensions.appLayout` |
| 独立 Ela 2.2.10 | [简体中文 1.0.5](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.5) | 820/820 | 1.0.4 缺少 8 条排列、文件夹和导入等提示 |

匹配组合逐项核对消息键、非空译文及格式参数。缺词时回退到默认消息。语言设置在重开工作台时生效。[显示语言](desktop-settings.md#语言扩展) · [应用排列与文件夹](plugin-management.md#用户入口)

| 发行 | 构建与交接 | 公开插件包 SHA-256 |
| --- | --- | --- |
| [Ela 2.2.10](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.10) | [构建](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/51932193663) · [交接](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/51933416313) | `a32cf3eb3301c951a0fa0aa7d5a7e0a260db3b4b458653781e39d3858715ae4e` |
| [简体中文 1.0.5](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.5) | [构建](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/51932223143) · [交接](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/51933384627) | `1e3599161e3338abe19081fcb35e6716d6380507102423dcafc311df115ae3ae` |

在隔离测试宿主中直接装配公开安装器的运行库、Ela 2.2.10、简体中文 1.0.5 的桌面词典与 UI 0.14.5。使用回环模拟模型，常规与最小组合、文件绑定、资料、导出、取消导出各执行一次，迟到结果执行三次。共 7 个场景、9 次运行全部通过。四次进程抽样核对了三个运行库、桌面和会话 UI 的模块摘要。未覆盖桌面在线升级流程、逐字语义和实体跨屏。

本地补充包 `Loom-2.2.10-companions-review.zip` 的 SHA-256 为 `85cce34918d3ebce439b37bcedc2af03cca6cef4b78471899bc0c20001e1a2a5`。含发行回执、消息与参数对照、运行日志和下述历史库诊断。

### Windows 历史路径诊断

对照 [Session 0.14.0](https://github.com/03PIE-Eve/Loom-AI-Session/blob/a6e3bb37d6a3ceec74f516366f4b4e3b772ff9fa/src/history/history_store.cpp#L1009-L1024) 的建库参数和 [SDK 文件清理接口](../sdk/include/plugin_runtime/module/qt_local_data_files.hpp)，用 40 组独立临时样本复核上述失败。普通路径下，数据库路径长 252、253、259 个字符时，首次写事务返回 SQLite 14，文件大小为零。260、264、280、320 个字符的样本在打开时就失败。

实验中只为 SQLite 加上 Windows 扩展路径前缀，写入恢复，但 260 个字符及以上的样本中，原 SDK 没有取得清理所需的文件句柄。后续修复须一起验证首次写入、重开、占用保护、归属检查以及受管和自选目录的清理。保留已有历史与配置，勿删除数据库尝试修复。此次诊断没有改变产品行为。

## 正式附件

[SDK 交接](https://github.com/03PIE-Eve/Loom/actions/runs/51916281637)和[安装器交接](https://github.com/03PIE-Eve/Loom/actions/runs/51918427914)均复核来源提交与附件。两个 GitHub Release 发布后均已锁定为不可变。逐一重新下载并检查文件内容，更新源选中 `v2.2.10`，大小与摘要相符。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| [`Workbench-SDK-2.2.10-windows-x64.zip`](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.10/Workbench-SDK-2.2.10-windows-x64.zip) | 9,333,575 | `fbdb08df47fb11d9cbb581f83d4351af21eff8e1a0637b4b4e0c1c1edb1fde4a` |
| [`Loom-2.2.10-windows-x64-setup.exe`](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.10/Loom-2.2.10-windows-x64-setup.exe) | 14,866,405 | `4b301dc94a3dbd11af54d40000405a66ea7872516a91b7ee12f6b957ffc5c80b` |
| [`Loom-2.2.10-windows-x64-setup.exe.sha256`](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.10/Loom-2.2.10-windows-x64-setup.exe.sha256) | 101 | `7ff20fb6708cb781379b10ab4a5705cd4cc7fbf1372cec6e9343d4d92432e8a9` |
| [`platform-release.json`](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.10/platform-release.json) | 272 | `7083d2d4cffdfea5aa36f38375956bb3ba4a093144c2d0aa8ab6a6d11c599dd1` |

[本批归档对账](runtime-release-review.md#2210-发行与联装对账) · [外部复现材料](runtime-consumer-review.md#2210-外部复现材料) · [签核状态](runtime-signoff.md)
