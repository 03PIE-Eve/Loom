# P2 · AI 插件组合验收

[实施计划与版本矩阵](ai-implementation.md) · [能力桥设计](ai-platform-bridge.md) · [安装与卸载规则](ai-plugin-installation.md)

**以下均为待验场景。** 先以同一批真实 Windows 包完成 A 线，再增加桥和平台服务验证 B 线。每组使用隔离工作区。包数只计原八个 AI 插件，三项工作台默认角色、桥、平台服务和测试业务另外记录。

## 安装测试基线

目标环境为 Windows x64、匹配的 MSVC、动态 CRT、Qt 5.15.2 和 [Workbench SDK 2.1.0](sdk-consumer.md)。2.0 和 2.1 均为契约 8，P1 原生服务还需要 2.1 的服务声明与工作区来源查询。

| 入口 | 现有差异 | P2-0 处理 |
| --- | --- | --- |
| [LLM 开始页安装测试](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/v1.3.0/tests/integration/start) | 公开版仍指定 WorkbenchHost 1.1.0，本地候选指定 2.0.0。`installed_host.cpp` 另有固定的 `platformVersion` | 用 2.1.0 精确配置集成目标。测试运行版本和契约从同批 SDK 声明取得，避免分别维护 |
| [Files 安装测试](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/tree/v0.7.0/tests/integration) | 公开版引用旧 LLM 文件面板、Files 0.5/0.6 和历史助手，本地候选仍要求 2.0.0 | 先修版本与夹具归属。P2-2 通过 `LOOM_AI_TEST_FILE_PANEL` 和两套新契约制品复验后删除旧入口 |
| 工作区来源 | LLM 旧安装夹具缺少 `workspace.origin`。只有已安装的真实运行实例才能作为平台调用者 | 参考[正式宿主](../app/plugin_workbench/workbench.cpp)的 `HostWorkspace::originLookup()` 和 [P1 双进程测试](https://github.com/03PIE-Eve/Loom-Platform/tree/v0.1.0/tests/native/host)，不伪造安装身份 |

先单独安装 AI Contracts，设置 `PLUGIN_RUNTIME_WORKBENCH_SDK`、`PLUGIN_RUNTIME_QT5152_ROOT`、`LOOM_AI_CONTRACTS`。八个插件各自在空构建目录使用安装前缀。以下是完成适配后的验证入口，以 Materials 的打包目标为例。

~~~powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release --no-tests=error --output-on-failure
cmake --build --preset msvc-release --target loom_ai_tool_materials_package
~~~

安装测试在 `Loom-AI-LLM/tests/integration` 独立配置。`LOOM_AI_TEST_RUNTIME` 指向隔离运行目录，`LOOM_AI_TEST_PACKAGES` 只放本场景所需包。`LOOM_AI_TEST_MODULE_BUILD` 指向同一 Loom 提交的构建目录，私有装载库只供测试宿主链接。运行前核对已登记的测试名，空测试集不能计为通过。

## 模型测试环境

| 类型 | 使用方式 | 可以证明什么 |
| --- | --- | --- |
| 不调用模型 | P2-0 的契约、安装配置、清单与负例。`start.installed` 覆盖安装和启停 | 版本、来源和入口行为。仅装包不能证明推理成功 |
| 模拟模型 | 本机回环固定响应，使用合成输入。注入断流、错误参数、重复调用、迟到答复和超时 | 协议边界、取消和故障路径，可重复计数 |
| 真实模型 | P2-1 起在能访问本机 vLLM 的 Windows 测试环境运行。`LOOM_AI_TEST_LIVE_VLLM` 指定模型 ID，`LOOM_AI_TEST_PORT` 指定回环端口，核对 `start.installed_vllm` | 真实流式问答、中止、用量与上下文。B 线还须使用支持工具调用的模型复验发现、派发、结果续写 |

当前 [LLM 端点校验](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.3.0/src/model/model_gateway.cpp)和 [WinHTTP 客户端](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.3.0/src/model/vllm_winhttp.cpp)只接受回环地址。默认地址为 `http://127.0.0.1:8000/v1/chat/completions`。端口选项不能指定另一台机器的 IP。

模型在另一台电脑时，优先在模型所在机器准备匹配的 Windows 工作台和可通过本机回环访问的推理服务，例如同机 WSL vLLM。仅更换聊天设备不会改变测试进程所在的机器。环境不具备时真实用例标为待验。远端模型直连按[模型协议扩展](ai05-extension-backlog.md#会话和模型扩展)另行评估，不改动当前本机策略。不要将真实凭据、私有文档或模型对话上传到仓库。

## A 线 · 无桥验收

| 编号 | 组合与操作 | 通过标准 |
| --- | --- | --- |
| A01 | 零 AI，分别安装和撤下五项 P1 服务 | 工作台和普通文档正常，文档实例、代次与草稿不变，构建无需 AI 仓 |
| A02 | 仅 LLM、Session、UI。安装审阅取消压缩，关闭自动标题等附加请求 | 一次短问答仅一次推理、一次历史提交。桌面离开后后台继续，重开不重发。任一基础包退出即收起会话入口 |
| A03 | 三包加 Compaction | 取消压缩保留原文及已提交摘要，旧预览作废。停用后短问答可用，超预算有明确提示 |
| A04 | 四包加 Agent、Harness，保持无 Materials、Files | 纯分析可用，缺失工具不展示。停止增强插件后直接问答仍可用。定时动作只结算一次 |
| A05 | 完整八包，不安装 P1 | 摘要错误拒读，文件读取取消后释放线程和句柄，旧回调失效。读取与发送分别授权。[开始页](ai07-start-page-ui.md)挂卸 200 次不重复订阅、发送或审批 |
| A06 | 安装、更新、重启、失败恢复和卸载 | 拒绝旧契约、缺必需配套、错误版本及摘要变化。中断恢复后配置和安装索引一致。普通卸载留数据，完全卸载仅清理确证归属的数据 |

A 线候选配套范围为 LLM 所需 UI、Session 各 `[0.12.0, 0.13.0)`，可选 Compaction `[0.4.0, 0.5.0)`，Agent 所需 Harness `[0.16.0, 0.17.0)`。本地导入使用原始 `.pluginpkg`，在线配套要求匹配仓库数字身份、不可变正式 Release、`plugin-release.json` 和资源摘要。P1 0.1.0 五个包按公开校验和单独导入。

## B 线 · 平台能力验收

| 编号 | 组合与操作 | 通过标准 |
| --- | --- | --- |
| B01 | A02 加 Agent、Harness、桥、Permission、Capability 和只读测试业务。无附件、无 Task | 新夹具 `document.stats` 只返回获准的合成字数。拒绝时端点 0 次，同意时 1 次。无效参数和未展示工具不可执行 |
| B02 | 加 Task 和文档导出。现有菜单、脚本夹具另装 Storage | 三个调用者独立申请 `document.export`。50% 取消不落文件，正常完成只写一次，晚取消保留已提交结果 |
| B03 | 等待审批时取消、撤桥、同名能力重发 | 迟到批准不派发，已签发未核销的批准撤回。旧工具与旧修订失效，新一代重新审阅 |
| B04 | 并发两轮，交换调用 ID、改参数、重复动作和伪造结果 | 批准、进度和回执不能跨运行串用。动作不重派，伪造续写被拒绝 |
| B05 | 分别在派发记录落盘后、外部提交后和回执写入时中断 | 重启后不自动重放待核实动作。实际文件、动作日志、模型请求数和历史结算可对照 |
| B06 | 分别停用并重挂观测、存储、任务、权限和桥 | 验证追踪缺失、工作区偏好隔离、事务回滚、受管发布等待和平台模式撤销。直接问答与普通文档保持可用 |

## 验收留证

每个场景登记测试目录对应的提交、SDK 与包 SHA-256、实际运行版本、PID、实例与代次、模型类型及版本、请求数、端点提交数、回执和未通过项。模型测试使用合成内容，可附用量、首个 Token 延迟、工具选择、执行耗时和恢复结果。自动化回放与真实推理分别记录。只有完成的组合才更新[工作项](ai-implementation.md)。

前期核对仅有候选八仓的源码清单检查、Linux 上 Materials 与 Compaction 的三项服务测试，以及 P1 的无桥 7/7、带原型桥 8/8 可移植测试。这些记录都不覆盖 Windows 契约 8 联装、真实模型推理或 P2 桥接插件。
