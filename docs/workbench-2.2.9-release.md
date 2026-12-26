# Loom 2.2.9 发行与验收

2026-12-25 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [总计划](roadmap.md) · [升级与回退](windows-installer.md#从-228-升级)

[完整安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.9/Loom-2.2.9-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.9/Loom-2.2.9-windows-x64-setup.exe.sha256) · [开发包](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.9/Workbench-SDK-2.2.9-windows-x64.zip) · [简体中文 1.0.4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.4)

## 这次升级的范围

工作台与 SDK 使用[同一份源码](https://github.com/03PIE-Eve/Loom/commit/17b8f71cbc2bcefa56b8896d6c3ffeb5dfbc8a56d72ab03d7b49f9571d6d28f8)。本次交付让验收工具能够针对包含采样修正的发行版重建探针。应用与内核的运行逻辑延续 [2.2.8](workbench-2.2.8-release.md)，预装 Ela 桌面 2.2.9、工作区扩展管理器 2.2.2、运行日志 2.2.0。现有契约 9 插件可保留。

[采样修正 #162](https://github.com/03PIE-Eve/Loom/pull/162) 将三种模式的观察时点统一到操作后 2 秒。[发行入口 #165](https://github.com/03PIE-Eve/Loom/pull/165) 从明确指定的标签取得源码提交、契约和默认角色清单，核对同批安装器和新装回执。采集与复核保留全部资源门槛。上一版[正式长稳失败](runtime-soak-plan.md#正式长稳)留档。

**长稳验收未完成。** [首轮五小时强化](runtime-soak-plan.md#229-强化结果)和[第二轮](runtime-soak-plan.md#229-第二轮强化)各完成 30 次角色重挂及导出，草稿和退出回执核对通过。私有内存中位数四个小时窗口严格递增，首末窗分别净增 3.61 MiB 和 4.73 MiB。两轮均未通过，本版尚未启动 25 小时正式采集。

## 安装后手验

1. 备份工作区、设置和插件数据，留存 [2.2.8 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.8)。从托盘完全退出工作台。安装器未做 Authenticode 签名，请先核对下方摘要。
2. 选择原安装目录。打开 **帮助 → 关于 Loom** 确认 2.2.9，重开原工作区，核对三个预装角色、扩展启用状态和配置。AI 插件和语言包仍单独安装。
3. 预装包损坏时，退出工作台后用同版本安装器修复。需要回退时另存新数据，选保留配置卸载，再安装 2.2.8 并恢复配套备份。直接覆盖降级会被阻止。

## 同批验证

| 验收 | 结果 |
| --- | --- |
| [源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/51709521584) | GCC 与 MSVC 各 513/513，MSVC 独立消费 1/1。内存检查 467 项正常结束，46 个故障注入场景的保留量逐项符合预期 |
| [SDK 构建](https://github.com/03PIE-Eve/Loom/actions/runs/51712420087) | 73/73。75 个公开与测试头文件和 2.2.8 一致，另核对 27 个导出目标、3 个 DLL、MSVC 19.44.35222.0 和动态 CRT |
| [角色源码与升级演练](https://github.com/03PIE-Eve/Loom/actions/runs/51712281097) | 桌面 249、扩展管理器 8、运行日志 11、宿主 28，共 296/296。Qt 容量单列 1/1，换版启动失败、取消恢复和恢复失败各 100 次通过。另有三轮短冒烟和隔离安装演练 |
| [正式安装器候选](https://github.com/03PIE-Eve/Loom/actions/runs/51714209021) | 一次性 Windows 普通账户 27/27。全新安装恢复 6/6，2.2.8 托管升级恢复 9/9。安装、修复、重装、基线及回退各阶段共 7 组 21 条角色 DLL 加载记录，与对应插件归档一致 |
| [Linux 候选回放](https://github.com/03PIE-Eve/Loom/actions/runs/51711345526)与 Windows 候选 | 输入逐条一致。每个平台均为 100 组 × 1,000 步，每组回放两次，同平台两次轨迹摘要相符 |

[首次联装](https://github.com/03PIE-Eve/Loom/actions/runs/51709629802)统一使用宿主 SDK，运行日志因要求精确版本 2.2.0 而拒绝配置。本批按[角色 SDK 锁](../tools/extension-sdks.json)复跑。运行日志使用 2.2.0，桌面和管理器使用 2.2.7，宿主使用 2.2.9。复算五份 JUnit 和两个联装报告，结果与原作业相符。演练产生的 2.2.10 只用于验证升级，正式安装器来自上表独立的候选作业。

## 正式附件

[SDK 交接](https://github.com/03PIE-Eve/Loom/actions/runs/51713850988)和[安装器交接](https://github.com/03PIE-Eve/Loom/actions/runs/51715724868)均校验主线提交、来源工作流和附件摘要。两个正式发行均已锁定为不可变，逐件下载核对。

| 版本与文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| [SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.9) `Workbench-SDK-2.2.9-windows-x64.zip` | 9,333,595 | `e6710d2489b3aa57c523342195f720251e15d08c99993898368847f607126ac5` |
| [工作台](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.9) `Loom-2.2.9-windows-x64-setup.exe` | 14,861,426 | `f7a62faa210757eaf09dfd70bd2e8fa3625abae1e8011c8265f58eb1a321875c` |
| 安装器同名 `.sha256` | 100 | `ef558c0c2f181898bcd8b287e82dc18afd79f1105b947e005737a45f784c2434` |
| `platform-release.json` | 271 | `84c5c75864eff9580b5f2de65396cae2821e7305f038a073b599417312a497cc` |

[SDK 复核](runtime-release-review.md#workbench-sdk-229) · [外部工程](runtime-consumer-review.md#229-外部复现材料) · [独立签核](runtime-signoff.md) · [四个插件换版条件](plugin-update-plan.md#已支持的四包)
