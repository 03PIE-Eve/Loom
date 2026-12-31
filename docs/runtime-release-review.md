# PluginRuntime 1.0 发布审查

[计划与签核标准](plugin-runtime-1.0.md#part-12) · [技术结果](runtime-progress.md#逐项验收) · [基线及消费者](runtime-baseline.md) · [路线图](roadmap.md#pluginruntime-10)

**PluginRuntime SDK 1.0.0 随 Workbench SDK 2.2.0 首次发布，2.2.1 至 2.2.12 沿用同一 PluginRuntime SDK 版本。** 经项目方授权，依赖环境的项目转入发布后补测。[工作台 2.2.0 和三个角色](workbench-2.2-release.md)按各自正式流程交付。[2.2.8 联装复验](ai9-2.2.8-results.md)和[维护者评审](runtime-consumer-review.md#维护者复核结论)均已通过。M3-09 仍为 `hold`。按[发布后补测与复核](#发布后补测与复核)完成独立复现和同批长稳后，再由平台与独立消费者双签。保留首次审查结果、失败样本和复测门槛。

| 使用场景 | 应选版本 | 迁移边界 |
| --- | --- | --- |
| 使用契约 8 插件及服务 | Loom 2.1.0、Workbench SDK 2.1.0、PluginRuntime 0.5.0、契约 8 | 使用原有插件及服务。无需替换安装目录的 DLL。 |
| 当前 Windows 工作台安装器 | Loom 2.2.11、Workbench SDK 2.2.11、PluginRuntime 1.0.0、契约 9 | Qt 上下文 ABI 为 2，Native C ABI 为 1.0。从契约 8 迁移须配套重建。2.2.0 的契约 9 包仍需满足工具链及模块依赖要求。 |
| 使用长目录文件接口的插件 | Workbench SDK 2.2.12、PluginRuntime 1.0.0、契约 9 | 本机路径转换为头文件实现。插件需要重建。用户可在 2.2.11 上更新已重建的 Session。 |

平台安装器、三个角色、通用服务和可选 AI 套件有独立发布流程。[通用服务集 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2)已按契约 9 发布。[契约 9 的 AI 套件和能力桥](ai-2.2-release.md)已单独发布。原有 0.1.0 服务包与[契约 8 AI 组合](ai-p2-acceptance.md)配套 2.1.0。源码联装用精确提交重建三个角色。回退开发环境时恢复整套 2.1.0 SDK、契约 8 插件和原构建目录，勿混用。

## 正式 SDK 制品

### Workbench SDK 2.2.12

[正式 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12) 更新 Windows 文件路径转换，沿用工作台契约 9 和 PluginRuntime SDK 1.0.0。Windows 安装器维持 2.2.11。[分仓发布与联装记录](ai-session-0.14.2-release.md#发行记录)列出摘要和验收边界。[外部复现材料](runtime-consumer-review.md#2212-外部复现材料)已完成两轮本机验证。

### Workbench SDK 2.2.11

[SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.11) 与[正式工作台](workbench-2.2.11-release.md)来自同一提交。PluginRuntime SDK 1.0.0、工作台契约 9、Native C ABI 1.0。外部桌面布局用例从设置返回开始页，按桌面模块标识核对应用图标。详见[同批验证](workbench-2.2.11-release.md#同批验证)与[公开附件](workbench-2.2.11-release.md#正式附件)。

### Workbench SDK 2.2.10

[公开 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.10)与[正式工作台](workbench-2.2.10-release.md)对应同一提交。PluginRuntime SDK 1.0.0，工作台契约 9，Native C ABI 1.0。[SDK 检查](https://github.com/03PIE-Eve/Loom/actions/runs/51912423953) 73/73。对比 2.2.9，`include` 下 76 个文件逐字节一致，包括 75 个头文件。另核对 27 个导出目标、3 个 DLL 和随包指南的本版下载入口。

[四仓联装](https://github.com/03PIE-Eve/Loom/actions/runs/51912374032)使用[角色 SDK 锁](../tools/extension-sdks.json)，五份 JUnit 与两份联装报告均复核通过。公开 SDK 和联装 SDK 分别构建，各 178 个文件，其中 155 个相同，差异为 20 个库文件及 3 个 DLL。对照 2.2.9 公开 SDK 与上述两批 2.2.10 文件，Core、Qt、UI 的 15,634、2,816、821 个导出名与序号一致。该检查限于导出表，不替代安装、运行和插件回归。各批独立记录二进制摘要。

### Workbench SDK 2.2.9

[SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.9) 与[正式工作台](workbench-2.2.9-release.md)使用同一主线提交。SDK 73/73，75 个头文件与 2.2.8 一致，27 个导出目标、3 个 DLL、Native C ABI 1.0、工作台契约 9。用公开 ZIP 中的两个模板独立构建页面和桌面包，核对产物声明的工作台版本及契约。ZIP 所附指南里的下载链接仍指向 2.2.8，请按[本版开发说明](sdk-consumer.md#使用已发布的-sdk)选用 2.2.9 或工程指定的精确版本。

[四仓复验](https://github.com/03PIE-Eve/Loom/actions/runs/51712281097)按[角色版本锁](../tools/extension-sdks.json)构建。对五份 JUnit 及该轮 SDK 和三份角色包运行 [check_integration.py](../tests/host/check_integration.py) 与 [check_private_roles.py](../tests/host/check_private_roles.py)。重算的 `integration.json` 和 `private-sdk.json` 与原作业逐字节相同。开发包、联装 SDK 和正式安装器按各自作业取证，保留独立摘要。签核状态见 [REV](runtime-signoff.md)。

### Workbench SDK 2.2.8

[开发包](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.8)和[工作台](workbench-2.2.8-release.md)使用同一主线提交。SDK 检查 73/73，核对 75 个公开及测试头文件、27 个导出目标和 3 个 DLL。发布后逐字节核对[正式附件](workbench-2.2.8-release.md#正式附件)。[三项插件换版](idle-service-updates.md)复用了现有端口和状态扩展，保留 SDK 1.0.0 与契约 9。此次验收未变更 1.0 计划中待补测和签核的项目。

2026-12-22 对[同批私有联调作业](https://github.com/03PIE-Eve/Loom/actions/runs/50710699429)另做离线对账。只取角色归档、实际构建提交、五份测试报告、SDK 与来源记录。按[作业顺序](../.github/workflows/sdk-artifact.yml)运行 [check_integration.py](../tests/host/check_integration.py) 和 [check_private_roles.py](../tests/host/check_private_roles.py)。桌面 249、扩展管理器 8、日志 11、宿主 28、容量 1 均通过。两份重算报告与原作业逐字节相同。

| 联调归档 | SHA-256 |
| --- | --- |
| 作业生成的私有宿主 SDK | `7711fd1afeb01d384033687f6ea29abbc5d8a019f289911b53c135071b4f851d` |
| `source-integration-evidence` | `9721c7adc3985951f3aacf1c5b56cf1a1b5810fb06bf7cac7bf5ed961da3c2f1` |
| `sdk-checks` | `8135339c348e72ebb3b2420f60b37716aa547a4fde1511bd987dda69fc0a1f93` |
| `integration.json` | `792bbbfc729db6a2b8b4c87c7b87ff52270776ff291c5ee2b56596923d39c259` |
| `private-sdk.json` | `14a11b82169b6071693bfc19676164ffdaee20f96fca76f139aab3a5eb8b7464` |

日志用 2.2.0 SDK 构建，管理器和桌面用 2.2.7 SDK，按[角色锁](../tools/extension-sdks.json)核对归档、头文件、编译器和契约。这条路径只用于私有升级演练。对外安装和外部消费另用[正式安装候选](workbench-2.2.8-release.md#主线与交付)及[正式 SDK](runtime-consumer-review.md#228-正式包与维护边界)。

### Workbench SDK 2.2.7

[SDK ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.7/Workbench-SDK-2.2.7-windows-x64.zip) 共 9,309,150 字节，SHA-256 为 `867150bc44a06a3b73d004b44ab3474dff25ff08ec7acfe78d44e749b4024a3c`。与[工作台安装器](workbench-2.2.7-release.md)来自同一提交 [`385307e7`](https://github.com/03PIE-Eve/Loom/commit/385307e7ce26623a0a23015e124a70f3c2682a089869b105cf0a730162d10fa4)。PluginRuntime SDK 1.0.0，工作台契约 9。

[发布构建](https://github.com/03PIE-Eve/Loom/actions/runs/50667910543)通过 73/73。复核 27 个导出目标、3 个 DLL 和 75 个公开头文件，`include/` 与 2.2.0 逐文件一致。新增的[组合能力](adr/0015-suite-management.md)属于工作台私有接口。[源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/50667981122)使用 2.2.7 构建桌面和管理器，运行日志继续锁定 2.2.0，四组测试共通过 296 项。独立签核、正式长稳与真实推理继续跟踪。

### Workbench SDK 2.2.6

[SDK ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.6/Workbench-SDK-2.2.6-windows-x64.zip) 共 8,811,044 字节，SHA-256 为 `f983b6eb5d8d020c9bf3dcf1e322caf49283f0377a6a1ae2cfbe2833c00c903b`。与[工作台安装器](workbench-2.2.6-release.md)来自同一提交 [`3049ca22`](https://github.com/03PIE-Eve/Loom/commit/3049ca22343d180539fedaf3d01f37bf9a5fd0df2ded1aebb77a337900494ccb)。PluginRuntime SDK 保持 1.0.0，工作台契约保持 9。

[发布构建](https://github.com/03PIE-Eve/Loom/actions/runs/50641540285)通过 72/72。复核 27 个导出目标、3 个 DLL 和 75 个公开头文件，`include/` 与 2.2.0 逐文件一致。[联装演练](https://github.com/03PIE-Eve/Loom/actions/runs/50641562740)将使用 Workbench SDK 2.2.0 构建的三个角色与新宿主一起验证，四组测试共通过 285 项。长稳、真实推理与独立签核继续跟踪。

### Workbench SDK 2.2.5

[SDK ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.5/Workbench-SDK-2.2.5-windows-x64.zip) 共 8,811,088 字节，SHA-256 为 `23d0d3e9e7bbfc6c6344cbe06d4a83890ca17ef896c53dd970a7fe1af281c419`。与[正式安装器](workbench-2.2.5-release.md)来自同一提交，沿用 PluginRuntime 1.0.0 和工作台契约 9。插件仓库可按各自的精确构建依赖选用 2.2.0 版 Workbench SDK。

[发布构建](https://github.com/03PIE-Eve/Loom/actions/runs/50628084039)验证 72/72，复核 27 个 CMake 目标、3 个 DLL 和 75 个公开头文件。与已发布 2.2.0 的 `include/` 逐文件比对一致。主线的 [Materials 联测](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50628893437) 覆盖同进程替换与失败回退，不计入长稳、真实推理或独立签核。

### Workbench SDK 2.2.4

[Workbench SDK 2.2.4](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.4) 与[正式安装器](workbench-2.2.4-release.md)来自同一提交 [`548036c1`](https://github.com/03PIE-Eve/Loom/commit/548036c14a61614e2fa945d5b69d4751f7e848d6dcc9ae9c10e6f349e8118197)。[主线构建](https://github.com/03PIE-Eve/Loom/actions/runs/50525529070)通过 72/72 项检查。核对了 27 个导出目标和 3 个 DLL。75 个公开头文件与 2.2.0、2.2.1、2.2.2、2.2.3 逐字节一致。[2.2.3 的 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.3) 已单独发布，同版工作台安装器未上线。三个预装角色继续使用 Workbench SDK 2.2.0 构建。

[SDK ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.4/Workbench-SDK-2.2.4-windows-x64.zip) 共 8,788,902 字节，SHA-256 为 `03ec6da249ea57ddb1981b811d37b3973e21e0ec88e6fe78db6b43c7ac0bd92e`。[上传作业](https://github.com/03PIE-Eve/Loom/actions/runs/50526729147)对应制品 `17325061882`。公开下载的 ZIP 与受测归档逐字节一致。

### Workbench SDK 2.2.2

[Workbench SDK 2.2.2](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.2) 与[正式安装器](workbench-2.2.2-release.md)指向同一提交 [`677683ab`](https://github.com/03PIE-Eve/Loom/commit/677683ab0503688b7b89681aac8d6589b9d89ed8eca70757b7ae263f74e38273)。[主线构建](https://github.com/03PIE-Eve/Loom/actions/runs/50500126899)通过 72/72 项检查。核对了 27 个导出目标、3 个 DLL 和 75 个公开头文件。三个预装角色仍以 Workbench SDK 2.2.0 构建。

[SDK ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.2/Workbench-SDK-2.2.2-windows-x64.zip) 共 8,788,679 字节，SHA-256 为 `7233f4a8325a1d7ac7b3015b605977a9a1d6b06b1832ddd2b62247a673873d45`。[上传作业](https://github.com/03PIE-Eve/Loom/actions/runs/50501266849)对应制品 `17314544532`。公开下载的 ZIP 与受测归档逐字节一致。

### Workbench SDK 2.2.1

[Workbench SDK 2.2.1](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.1) 与[正式安装器](workbench-2.2.1-release.md)指向同一提交 [`05c19865`](https://github.com/03PIE-Eve/Loom/commit/05c198659d80c2ad332e4cd9c0b9c6ceb7f29be9e4ce8bb047c08fed40966f68)。[主线构建](https://github.com/03PIE-Eve/Loom/actions/runs/50480929270)通过 72/72 项检查，核对了 27 个导出目标、3 个 DLL、工作区就绪与子树调用策略示例。与 2.2.0 正式 ZIP 对照，75 个公开头文件逐字节一致。

[公开 ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.1/Workbench-SDK-2.2.1-windows-x64.zip) 与[上传作业](https://github.com/03PIE-Eve/Loom/actions/runs/50482019870)使用的制品 `17307770297` 逐字节一致，共 8,788,662 字节，SHA-256 为 `a0a045ab3bc5bb5a33d3049337e0bab0a805244b39a1d765a0ddbca3b87744cf`。

### Workbench SDK 2.2.0 首次交付

[Workbench SDK 2.2.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0) 于 2026-12-18 发布，标签 `sdk-v2.2.0` 指向 [`5c829146`](https://github.com/03PIE-Eve/Loom/commit/5c82914621eee2c7de39cc1e61a573aabe4a4fe72979e98877ac7ebdfca55d8e)。[下载 Windows x64 ZIP](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.0/Workbench-SDK-2.2.0-windows-x64.zip)。本次仅发布这一个附件。已核对不可变发行状态和标签。公开下载的 ZIP 与[主线手动构建](https://github.com/03PIE-Eve/Loom/actions/runs/50217112947)的制品 `17192522406` 逐字节一致，共 8,781,978 字节。[草稿附件校验与上传](https://github.com/03PIE-Eve/Loom/actions/runs/50221329618)保留原始字节。该次 SDK 发布时工作台安装器仍为 v2.1.0。

同次作业使用 MSVC 19.44.35222.0。独立复算 75 个公开头、27 个导出目标、模板、联装包、恢复记录和发布清单。[两轮回归结果及提交顺序](runtime-progress.md#主线合并与回归)记录切换版本前后的验证范围。下表中的三个角色使用[锁定源码](runtime-progress.md#sdk-10-联装输入)构建。角色包和私有安装器只供演练。

| 文件 | SHA-256 |
| --- | --- |
| 发行 ZIP | `59c174a202c4ec1e306b1c67969e3ac45f1f540639e7dd9b87a7a75d7e7bb57a` |
| runtime-logs 联装包 | `c4238affafcbde6d1530f749b5c8bd2e3641b3c4b3acdf115d7eaec835c00aec` |
| workspace-extensions 联装包 | `a86565595ba4a44efd188a7ee77ae78d73d83487d94a1e3c870bbb0eaff5fb8b` |
| desktop 联装包 | `7450f0c38f056a5582c847edf12b4e1ac0047f20badafe10b90ebe3f49cfedc6` |
| 私有 2.2.1 安装器 | `939e8c87e5a178f4cb872130d9ac6bbfa27a4f90c5c4b199b968ed9cc34c7602` |
| 全新安装恢复记录 | `873c0afd221bdc553ba71f5718ed4f43107397774aae3dbb46a164541f92aff8` |
| 托管升级恢复记录 | `77fe941410df1dc95a2090f2c17fa69e74bea5884cd412a16b2f2582fad04e4a` |

另从发行 ZIP 取出头文件，在 Linux 单独编译 C11 插件。基础表和扩展前缀均完成创建、启动、停止和销毁。错误 major、过短表和未知必需能力各只查询一次，未创建实例。Windows 装载、摘要预检和 Qt 消费者以同批 Windows 报告为准。

本批 `review.json` 与按同一提交重新计算的结果一致。M3-09 A 仍缺签核。后续按[发布后补测与复核](#发布后补测与复核)逐项留证。即使 SDK 已交付，也不能将短测计作完整长稳，或将私有升级演练计作正式安装器验收。

## 支持矩阵与迁移

| 范围 | 当前承诺与迁移操作 |
| --- | --- |
| Core、Testing | C++17。按[无 Qt 示例](sdk-consumer.md#先运行不依赖-qt-的组合示例)使用同一安装前缀，插件与消费者全部重新编译。Testing 仅用于夹具，单独请求该组件。Linux GCC 跑源码回归，发行 ZIP 面向 Windows x64。 |
| Qt、Ui、QtPluginSdk、QtUiPluginSdk、DesktopSdk | Windows x64，Qt 5.15.2，MSVC 工具集 14.44.35207，Release 动态 CRT。按 ZIP 中的精确编译器版本重建。对照[安装拒绝矩阵](runtime-installation.md#验收矩阵)，禁止拼接多个前缀。 |
| WorkbenchHost | 工作台及配套角色使用。导出的传递依赖和私有头不构成稳定插件接口。用同一 SDK 重建日志、管理器和桌面，锁定各仓提交及包摘要后执行[联装](runtime-integration.md)。 |
| Native C | 按[原生协议](abi-v1.md)复核 major、表长、必需能力和摘要。C++ 消费者重编时仍需单独验证 C 协商。 |
| 配置与生命周期 | 默认换代。仅双方都声明支持的变更可[原位提交](runtime-configuration.md)。[观察接口](runtime-diagnostics.md)仅提供只读证据。[M2-07 至 M2-09](runtime-experiments.md)限于示例与隔离验证，正式宿主默认行为不依赖这些试验。 |

从 `6b358006` 到当前源码，公开 SDK 新增 composition、config_cell、lifecycle、registration、scoped_timer 五个头，另增加独立 testing/fixture.hpp。变更八个已有头，涉及事件、实例、内核、服务和四个 Loader 接口。原生 ABI 头未改。M3 的验证代码不随 SDK 安装。可用以下命令复查具体改动与导出目标。

```sh
git diff 6b358006 -- sdk/include sdk/testing cmake/PluginRuntimeSdk.cmake
```

如需回退，先停止接收新业务并排空调用。归档当前工作区和用户目录，按[升级与恢复手册](runtime-recovery.md)核验上一版宿主及三角色，使用上一版检查器只读预检。遇到不兼容数据，保留现场，恢复与旧版本配套的备份。不可将本轮私有安装器用于生产。

## 归档审查

从同一轮 SDK 作业取得 SDK ZIP 和源码联装证据。先按[四仓对账](runtime-integration.md#从同一工作流复核)核验五份 JUnit、角色包和工作台回执。用 GitHub 归档元数据提供的完整 SHA-256 和构建提交复核。文档改动后重新生成清单，签核时复核清单中的计划摘要。

```sh
python3 tools/runtime_release.py --sdk "$ZIP" --sha256 "$SHA256" --commit "$LOOM_COMMIT" \
  --sources "$INTEGRATION/sources.json" --output review.json --require-prerequisites
```

[复核程序](../tools/runtime_release.py)检查 ZIP、75 个头、导出目标、三个 DLL、三份安装工程、两个 CMake 包的版本和三份角色包。错配时直接报错。验收清单须保留全部 30 个任务及各自 A、B 两条断言。仅 27 项必做任务计入统计。其余 26 项仍有未通过断言，或 SDK 尚未切到 1.0.0 时，程序写入 `hold`，上述命令返回 1。移除 `--require-prerequisites` 可只生成清单。即使进入 `manual-review`，仍须核对 M3-09 自身的两条断言、实际证据、正式版本及两份签核。清单不会签发发布许可。

## 发布后补测与复核

### 2.2.10 发行与联装对账

2026-12-26 复核 19 条发行、41 份附件，含[本版工作台和 SDK](workbench-2.2.10-release.md#正式附件)、[上一版回退包](workbench-2.2.9-release.md#正式附件)、三个预装角色、八个 AI 插件和能力桥、五个通用服务、语言包及两份契约。17 条发行已锁定为不可变。对 [Platform 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2) 和 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0) 另核对附件摘要。

- 核对 13 份插件清单、8 条校验和、两版工作台发行清单、17 份原生包及其 DLL。14 个可选原生包的[换版分类](plugin-update-plan.md#2210-四包回归)维持 4 个空闲换版、4 个原 DLL 重建、6 个重启。更新源选中 `v2.2.10`，安装器字节数和 SHA-256 与公开下载相同。
- 归档输入 SHA-256 为 `963bfb3e40ab25e7a01580e0b7b7ec8540e3199d662a151f3236c24f27d2eabd`，复核记录为 `b951620a12e6e11cf4a2661e9b8ec0b0b9a6ea239cea3b8a16a2dc4ebc252f93`。[离线联装](workbench-2.2.10-release.md#离线业务联装)对照 SDK 和安装器各 32 项。短演练见[实机记录](runtime-soak-plan.md#2210-实机记录)，[本机真实模型](ai9-2.2.8-results.md)仍按实际批次计。

### 2.2.9 发行与联装对账

2026-12-25 复核 19 条发行、41 份附件，包含本批[工作台和 SDK](workbench-2.2.9-release.md#正式附件)、上一正式安装器 2.2.8、三个预装角色、八个 AI 插件和能力桥、五个通用服务、语言包及两份契约发行。17 条发行已锁定为不可变。复用不可变归档时，重新查询发行身份、附件名称、大小及摘要，并重新计算本地文件摘要。重新下载[平台服务 0.2.1](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.1)及[平台契约 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0)的附件核对。

- 13 份插件发行清单、8 条校验和、两份工作台发行清单、17 份原生包及 DLL 一致。14 个可选原生包中，4 个支持空闲换版，4 个只支持重建实例，6 个更换已加载镜像须重启。下一次实际换版按 [HOT](plugin-update-plan.md)单独验收。
- 本批归档输入 SHA-256 为 `049a0393d73fc5562c8936b58e5a4a36196f56c6b137bb9eeaa2a2e69314c7e5`，技术复核记录为 `baff770bd365389da229f5af0ac094f98bf8b2182b42453bbcf4549ee2d2ffdf`。本次覆盖工作台发行和包内容。[AI9 业务与模型验证](ai9-2.2.8-results.md)保留实际受验版本。

### 2.2.8 发行与联装对账

2026-12-22 重新读取仓库的 19 条正式发行，下载 41 份附件。核对发行标签、资产名、大小和 SHA-256，检查 13 份插件发行清单、8 条独立校验和、[2.2.7 回退包](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.7)及 [2.2.8 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.8)的产品标识、版本和安装器摘要。安装器的摘要分别匹配候选回执的基线与目标字段。SDK 另用 `inspect_sdk` 核对公开面。

- 17 条发行已锁定为不可变。例外为 [Platform 0.2.1](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.1) 与 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0)。前者五包均匹配联装输入和 `SHA256SUMS`。后者 ZIP 摘要为 `df19ea5a0f70bc499f25472c5eb5d41c91cb32ecbfdf55b84697365cb786e652`。使用前仍需复核摘要。AI Contracts 3.2.0 只含标签，无附件。
- 以 [LLM 锁](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/17569e775a038b018004bbd045340bb76483f74c/tests/integration/installed-packages.json)和[能力桥补充锁](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/blob/3bd97129ca23811501715347b7c750fe0251d852/tests/installed/platform-packages.json)重建输入。17 个原生归档的模块、构建版本、契约、库摘要和 4 条配套关系通过。3 个内置角色与安装器锁一致。14 个可选包中 4 个允许空闲换版、4 个原镜像重建、6 个重启生效。简体中文 1.0.4 独立检查版本和数据包，不计作原生插件。
- `inputs.json` 的 SHA-256 为 `21333a251b6e581bb392f63ce7e8c18664409e53798e06e3078de6b2d3b2492f`。相对 [AI9 首轮 B 线](ai9-2.2.8-results.md#b-线)，唯一变更是 UI 0.14.4，其[增量复验](ai9-2.2.8-results.md#ui-0144-增量复验)已通过。此处记录制品复核结果，人员结论和签核另见 [REV](runtime-signoff.md)。

### 2.2.0 历史对照

[合并 #131 后的回归](runtime-progress.md#合并-131-后的回归)以契约 9 验证源码。另在 2026-12-18 08:42 UTC 复核 18 条正式发行，含 2.1.0 回退基线和无附件的 AI Contracts 3.2.0。39 份附件的大小和 SHA-256 均与发行元数据相符。核对三角色、五个通用服务、八个 AI 插件及能力桥的包清单、DLL 摘要、Qt 元数据和四条伴随关系，17/17 匹配工作台 2.2.0、契约 9。未执行模型测试。

其中 16 条发行被 GitHub 标记为不可变。[Platform 0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) 与 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0) 的 `immutable` 仍为 `false`。两条发行的 8 份附件均已重新下载，与历史留存逐字节相同。该结果仅证明复核时的内容，复用时仍须检查固定摘要。没有改动发行设置。

已复核正式工作台的 26 项必测记录、五组共 15 次角色加载、全新安装 6 步和托管升级 9 步。另用正式角色包和另一批同版本 DLL 构造混用反例，[长稳工具修正 #132](https://github.com/03PIE-Eve/Loom/pull/132)在启动前及离线核查时拒绝此组合。正式安装的加载回执均与各自包内 DLL 一致。补验 2.2.0 时，采集器与探针仍须来自 `v2.2.0`，使用修正后的工具单独复核。该修正已合入主线。在[工具分支的 Windows 联装](https://github.com/03PIE-Eve/Loom/actions/runs/50263809226)中，新采集器对三个角色预检通过，同进程三轮轮换和离线复核通过。正式长稳计量仍为零。

### 当前复核入口

[M0-02 A 的分组归档](runtime-baseline.md#契约-9-复验证据)和 [M3-03 B 的同机计时](runtime-performance.md#契约-9-主线比较)已完成。[M1-08 B、M3-06 B](ai9-2.2.8-results.md) 及 [M0-03 A](runtime-consumer-review.md#维护者复核结论) 已通过。下表列出剩余四条必做断言。

| 任务 | 责任人 | 下一次签核前所需证据 |
| --- | --- | --- |
| M1-09 A | 未参与实现的开发者 | [正式 SDK 外部工程](runtime-consumer-review.md#2210-外部复现材料)在 Windows 自动运行通过，仍需开发者从干净安装树按教程复现并记录过程。 |
| M3-07 A、B | 质量和宿主负责人 | 独立 Windows x64 设备，使用最终候选和三角色[连续计量](runtime-soak.md)。[修复后的五小时复验](runtime-progress.md#修复后的五小时强化)仍触发四个私有内存中位数连续递增的门槛。[后续修复](runtime-progress.md#重挂分配栈与中断样本)当时仅完成短测和部分采样。[2.2.8 强化](runtime-soak-plan.md#隔离桌面复跑)通过，[正式采集](runtime-soak-plan.md#正式长稳)首轮因静止点与资源超限未通过，[2.2.9 两轮强化](runtime-soak-plan.md#229-第二轮强化)均因四窗私有内存中位数递增未通过。[2.2.10](runtime-soak-plan.md#2210-实机记录)预检和演练通过。强化与正式采集暂缓。预检、演练与强化均不计入正式时长。完整预热后满 24 小时，1,440 份分钟样本、144 轮停启与唯一导出。替换制品或重启须从头复测。旧版 2.1.0 补验独立进行。 |
| M3-09 A | 发布负责人、平台及独立消费者复核人 | 逐项核对其余 26 项、严重缺陷、跳过项与最终安装器。[正式候选验收记录](workbench-2.2.10-release.md)已包含配套角色、安装、升级、修复与回退。仍须核验完整长稳和独立复核。复核两份签名、不可变制品及实际回退路径。 |

任何必测项失败均保留失败报告、修复提交和复测范围。对于同一输入有多次运行的情况，保留各次结果。源码联装的成功不能取代最终安装候选验证。

## 本轮制品索引与结论

以下为切换到 SDK 1.0.0 之前的 M3 开发批次，不能用于核验新发行 ZIP。

[Windows 作业 50207988418](https://github.com/03PIE-Eve/Loom/actions/runs/50207988418)使用 [686bb32](https://github.com/03PIE-Eve/Loom/commit/686bb32ad8038f3a667f9e7e71ee211bb6797a1f152961ebc4cbc9106791998a)。源码联装使用 SDK 0.5.0、产品 2.1.0 和契约 8。安装演练只在隔离工作树把产品改为 2.1.1。下表的后继安装器只供本次演练。工件保留期受 CI 限制，须与签核时的正式发行归档分开管理。

| 输入或回执 | SHA-256 |
| --- | --- |
| SDK ZIP | `553dd56c7ac9cfadef9e208f296e737731685cefb27ffb11d7d65d53b5c60c46` |
| Runtime Logs `516b1f9e` | `c6fc18b7dea7f1b4b5da0727cdd6ef0c72794a8e214eb1b02a1cd07372037397` |
| Workspace Extensions `57a6d800` | `c7e3dd7a8524ec2050e30b249ef083b93e1ee03324fa2717c8396675c249dc0c` |
| Desktop Ela `ff341d8e` | `071c8f478a76ae247760f499ad0398a7343b6492b77415c97d2aaad2acad1c93` |
| 正式 2.1.0 安装器 | `977172e211ee524b9f85d41772bcc337fd65d2e4d05dfa397353ad4371be73b8` |
| 私有 2.1.1 安装器 | `9949671900475985bd4e54b011f7cd0bb2eca38749b5b989da147655640c8fb5` |
| 全新安装 recovery.json | `60add546e36c2d95553275af8edde5e0be3efd8c72fbbb1b6f0f1ab85d7d57bd` |
| 升级回退 recovery.json | `cf21cab0eca1b367addc7af8368d211f293204c0b2732c8782e329b37d4ed3d9` |

下载同一作业的 SDK ZIP、sdk-checks 和 source-integration-evidence。后者的 source-integration 子目录包含四仓原始报告、角色归档、integration.json 与 review.json。复算 75 个安装头、7 个 PluginRuntime 目标和 20 个工作台目标的清单，确认 SDK、宿主契约、模板、三角色与归档输入一致。独立复算的审查内容与工作流生成的 JSON 一致。M3-09 B 仅确认当前制品对账及暂缓处置已完成。

**M3-09 A 未通过。** 其余 26 项中，19 项技术断言完整。未完成的 7 项共缺 8 条断言，加上签核本身共 9 条。当时 SDK 仍为 0.5.0。未确认最终严重缺陷清单、正式 1.0 归档或双签。当时技术判定为 `hold`，该批未发布。
