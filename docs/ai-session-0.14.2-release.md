# Session 0.14.2 与 Workbench SDK 2.2.12

2026-12-31 已分仓发布。使用 [Loom 2.2.11](workbench-2.2.11-release.md) 的用户在扩展管理器更新 [Loom AI Session 0.14.2](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.14.2) 即可。若本次启动已载入旧插件，请先保存草稿，等正在进行的回答结束，再从托盘退出并重新打开 Loom。无需另装 SDK 或替换工作台 DLL。

## 受影响的目录

Windows 上，主文件 `history.sqlite3` 的路径长 252 个字符时，再加上 `-journal` 就可能使首笔事务失败。另一种表现是长目录内的数据库确实存在，卸载时却被当作文件缺失。仅缩短默认路径无法覆盖用户选定或以前使用过的目录。

- [Loom #180](https://github.com/03PIE-Eve/Loom/pull/180) 在 SDK 中统一 Windows 固定盘路径转换。检查目录、打开数据库和清理附属文件都采用同一套规则。保留父目录固定、重解析点、多硬链接和占用检查。
- [AI Contracts #15](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/15) 将下载摘要、构建、消费测试和插件清单锁至 2.2.12。AI 接口仍为 3.2.0，已锁定其他提交的插件不随之换版。
- [Session #18](https://github.com/03PIE-Eve/Loom-AI-Session/pull/18) 通过 SQLite 自带的 `win32-longpath` 连接数据库。保留历史位置、提醒身份、文件格式、独占事务及同步策略。目录须位于本机固定盘，排除盘符根目录。

## 更新与卸载

| 操作 | 可观察结果 |
| --- | --- |
| 在已加载 0.14.1 的工作台更新 | 已选择 0.14.2，当前进程继续使用旧插件。重启后运行 0.14.2，旧会话可读，待重启标志清除。 |
| 卸载并保留插件数据 | 移除安装包。工作区可能仍显示缺失引用，重新安装后能找回目录设置和历史。 |
| 卸载并删除插件数据 | 清除已登记的工作区实例、目录选择、托管历史和已核实归属的历史库及其附属文件。重装并再次冷启动后会话为空。 |
| 目录或文件无法安全处理 | 占用、共享链接及托管库归属异常会阻止清理。请解除占用或排除异常后重试。自选目录内的其他数据库、原文、导出和其他插件的数据保留。 |

以上操作针对单个 Session 插件。[工作台卸载时删除配置](windows-installer.md)另有范围。若需要清除历史，应先执行 Session 的「卸载并删除插件数据」。

## 发行记录

| 制品 | 发行来源 | SHA-256 |
| --- | --- | --- |
| Windows 2.2.11 安装器 | [已发布的运行环境](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.11) | `eaf9663a05c1ec3b2aebca732c7df1d70bc377c5e9e638fd73f80d44692b0ee9` |
| Workbench SDK 2.2.12 | [构建](https://github.com/03PIE-Eve/Loom/actions/runs/52892271089) · [发行](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12) | `1fc43394852c21fe02d0aa7692635e6923bfc08014f6c93b4c8a6d7733a536e0` |
| Session 0.14.2 插件包 | [构建](https://github.com/03PIE-Eve/Loom-AI-Session/actions/runs/52897225243) · [下载](https://github.com/03PIE-Eve/Loom-AI-Session/releases/download/v0.14.2/loom_ai_session.pluginpkg) | `c233d1806c3bcecadd1778db977ced480a4a471dc3968170d0c4cec915dbff8d` |
| Session 发行清单 | [下载](https://github.com/03PIE-Eve/Loom-AI-Session/releases/download/v0.14.2/plugin-release.json) | `c90353521c600c22035630cde17655e3c2359f173f0a389778c9a437edaa65c6` |
| Session 内置 DLL | 包内 `module.json` 及实际加载记录 | `8b65840c6d097dae875abcc573c22f27b90cae3e85fcdf1706652fb3b7e16083` |

两份新发行均已锁定。公开下载的 SDK、插件和清单与构建原件逐文件一致。跨 17 个仓核对 20 条发行、41 份附件，包含升级前后的两个 Session、两个 SDK 和一个 Windows 安装器。18 条发行已设为不可变。Platform 0.2.2 和 Platform Contracts 1.2.0 的 8 份附件已重新下载，对照摘要通过。源码版 AI Contracts 3.2.0 的发行记录没有附件，实际构建固定到 [c5c7577](https://github.com/03PIE-Eve/Loom-AI-Contracts/commit/c5c7577ceff930eadd49dc07a3d541ab68758480)。

## 实际验证

Windows x64、Qt 5.15.2、MSVC 19.44.35222.0、工作台契约 9。隔离测试宿主取自 [2.2.11 发行提交](https://github.com/03PIE-Eve/Loom/commit/102ef3ad7004d5498a677543db22193b25804b494520bbf1a878f4e40d343a26)，使用安装器解出的运行库和角色。核对实际进程加载的三个 PluginRuntime DLL 和三个 Qt DLL。正式插件包用于以下联装，模型和用户资料按用例隔离。

| 范围 | 结果与边界 |
| --- | --- |
| SDK 与独立消费 | SDK 74/74，76 份头文件与本机构建一致。AI 契约独立消费 2/2，新构建基线拒绝 2.2.11 开发包。 |
| Session 离线 | 本机、PR、主线构建的 28 个用例名称一致，均通过。包括旧空主文件、事务日志越界、中文目录、重新打开、占用拒绝、重复清理和同名外部库保护。 |
| 开始页和平台 | 离线联装分别为 17/17、15/15。临时根目录长 103 个字符时，0.14.1 曾复现开始页不显示会话，0.14.2 通过。 |
| 升级与完全清除 | 另用两项隔离夹具。其一在四个进程间核对旧库、更新待重启、长 401 字符的中文数据库路径、两种卸载和重装。其二在 398、399 字符路径验证切换目录、完全清理和原文保留。使用真实扩展管理器与合成回答。 |
| GitHub 在线安装 | 在干净测试工作区从五个入口审阅和安装，含 LLM 配套包和能力桥。九个 AI 插件的版本和归档摘要与已核对输入一致。 |
| 本机 vLLM | 最小三包为 LLM 1.6.0、[UI 0.14.6](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.6)、Session 0.14.2。临时根目录分别长 86 和 207 个字符。两组各问两轮，均回答 `42`，每轮推理一次。两轮用量分别为 19+3 和 38+3 个令牌。关闭再打开后对话、答案及计量一致，没有重发请求。 |

真实问答仅访问本机回环地址的 `qwen35-4b`。该 WSL 环境的 CUDA 编译器和头文件版本不同，验证时仅为临时进程设置 `VLLM_USE_FLASHINFER_SAMPLER=0`，使用已有采样实现。使用纯文本，不涉及图片或远端模型。

本批覆盖 Session 变更影响的路径。[此前 AI9 十二组结果](ai9-2.2.8-results.md)按原制品保留。[当前专项](roadmap.md#后续专项)仍为 26/33，独立开发者复现、长稳、多屏和最终双签分别记录。
