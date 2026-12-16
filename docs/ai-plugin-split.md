# Loom AI 八插件实施与验收

> 本文记录 Loom 1.x 的 AI 套件。Loom 2.0 独立发布，旧原生包需按工作台契约 8 重建。参见[当前安装指南](windows-installer.md)。

**AI-07 至 AI-16 已在 Loom 1.1.0 正式交付。** [下载、安装与升级](ai-1.1.0.md) · [各仓版本和校验值](ai-1.1.0.md#各仓库的正式包) · [开始页设计](ai07-start-page-ui.md) · [安装与失败回滚](ai-plugin-installation.md) · [旧版本回归范围](ai05-delivery-plan.md)

[第八批预览版安装与验证记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-8.md) · [第七批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-7.md) · [第六批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-6.md) · [第五批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-5.md) · [第四批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-4.md) · [第三批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-3.md) · [第二批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-2.md) · [首批预览版记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-1.md) · [专项 PR 索引](#专项-pr-索引)

2026-12-15 已完成 8 个 AI 插件的独立发布和四包在线联装。第八批的八个 AI 包与正式包内容一致。平台请使用 1.1.0 正式安装器，内含预览安装器之后的配置清理修复。

## 安装、服务与交互

1. 安装 LLM 时列出 UI、Session 和默认选中的可选 Compaction。离线导入从同一目录解析配套包。安装 Agent 时一并列出 Harness。每个插件独立启停、更新与卸载。
2. 桌面始终提供「开始」页、插件区和品牌动画。UI、LLM、Session 任一缺失或未就绪时，插件区保持展开，箭头、焦点、快捷入口和透明热区全部不可用。就绪后由用户点击箭头进入会话。原 AI 页签退出。
3. 没有 Agent、Harness、Files 或 Compaction 时仍可正常短问答。不要求指定工作区文件夹。模型未配置时在会话里设置回环端点和模型，不能误发至外部服务。
4. 关闭抽屉或替换 UI 只解除订阅。Session 保存已接受运行、原始消息和公开事件。停用执行依赖时取消对应运行，重开会话仅回看，不重新发送。更换模型或资料后必须重新批准。
5. 契约切换采用 WorkbenchHost 1.1.0、PluginRuntime SDK 0.4.0、工作台契约 7、原生包格式 2、语言资源格式 1。旧原生包需重编，不做旧会话或配置导入。安装新版不会擅自清除旧用户目录。平台升级需要重启，桌面与语言包仍按原生驻留规则处理。切换桌面不在本次范围。

## 分仓边界

所有仓库归 [03PIE-Eve](https://github.com/03PIE-Eve)。[Loom-AI-Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) 是仅供构建使用的 CMake 接口包，不计入八个插件。各仓只使用已安装 SDK，禁止引用相邻仓库私有头文件。

| 仓库 | 对外职责 | 明确排除 |
| --- | --- | --- |
| [UI](https://github.com/03PIE-Eve/Loom-AI-UI) | 贡献会话视图、输入、侧栏、模型设置表单、进度、审批、报告展示与导出 | 独立页签、SQLite、模型连接、审批裁决 |
| [Session](https://github.com/03PIE-Eve/Loom-AI-Session) | 会话与工作区索引、持久化、提交幂等、任务状态、按次授权和回看 | 网络、可视控件、模型编排 |
| [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction) | 按模型预算选取前缀、生成并验证摘要 | 写历史、删除原文、持有凭据 |
| [LLM](https://github.com/03PIE-Eve/Loom-AI-LLM) | 本机模型发现、配置与系统凭据、单次生成、流式增量、用量、取消 | 页面、会话归档、工具执行 |
| [Agent](https://github.com/03PIE-Eve/Loom-AI-Agent) | Wuwe 编排步骤、任务决策、计划和技能 | 宿主管理、直接读取文件 |
| [Harness](https://github.com/03PIE-Eve/Loom-AI-Harness) | 任务执行、授权、执行预算、取消与工具分派 | 绘制审批、持有模型密钥 |
| [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files) | 已选根目录、文件浏览、查找、版本校验、只读预览及差异 | 任意路径写入、隐式发送给模型 |
| [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials) | 读取本轮获准的不可变资料快照 | 访问工作区目录或历史数据库 |

## 交付顺序与关口

| 阶段 | 交付与验证 | 进度 |
| --- | --- | --- |
| AI-07 开始页与 UI | 无服务时只显示动效与插件区。验证依赖启停、展开与折叠、独立 UI 退役 | 原生桌面和真实安装已验证 |
| AI-08 会话 | 无文件夹首次提交、多轮、取消、搜索、分支、后台写入、冷启动回看 | 多轮、敏感历史授权、节录隔离、自动标题和重启回看已验证。第三批验证跨工作区检索、归档只读、短词回退和定位。第四批核对失败重试沿用原任务与原快照，保留未发草稿 |
| AI-09 模型 | 仅本机 vLLM、独立模型设置、令牌测量、流式取消、工具消息校验 | 本机 qwen35-4b 已验证文本和图片复用，配置提交失败的凭据回滚已测。第三批通过已存、临时和匿名三种模型目录请求测试 |
| AI-10 压缩 | 可停用、预览与应用、恢复原文、自动触发、超限反馈 | 第四批自动压缩改为默认关闭。验证授权重开、切换模型后撤销、当轮资料计量、超限保留草稿和手动还原。本机实测 3584 / 4096 token 触发摘要。第八批验证自动压缩中止、保留草稿和增量合并 |
| AI-11 Agent | Wuwe 多步调用、增强模式、技能和计划 | 计划步骤、澄清、摘要技能、委派、团队、目标和上下文度量已测。第三批跨三次启动验证草案审核，第五批验证检索技能、目标审批、拒绝和授权撤回。第七批验证同名技能版本、草稿隔离、交付物和子会话定位。第八批验证问询历史和团队中断 |
| AI-12 Harness | 逐次审批、拒绝、取消、任务重建、调度 | 实际批准、拒绝、三阶段工作流、提醒、资料与模板预约及重开回看通过，第五批跨四次启动验证两次周期执行和防重放。第七批验证资料摘要中断后由用户重试，按原回执恢复且不重复读取 |
| AI-13 Files | 工作区浏览、查找、只读预览、搜索后按次审批读取 | 第三批已验证单独留存原文、重开与 4 KiB 节录，实测 PNG、PDF、Markdown 与版本变化的拒绝和重查。第五批已验证本轮差异审阅、目录文字引用、普通检索扩展命中回看及篡改回退 |
| AI-14 Materials | 快照身份、审批范围、拒绝不泄露正文 | 获准读取与拒绝两条真实链路已通过。第五批删除源文件后核对本机不可变快照 |
| AI-15 配套安装 | 审查确认、选装、缺包、版本冲突、下载摘要、回滚 | 第四批三次启动验证升级、禁用状态、包复用、卸载保留配置和移除工作区引用。第五批用 GitHub 预发布样本核对身份和摘要。第六批在临时配置中验证六包卸载和重装、Agent 与 Harness 完全清理。正式版通过匿名联网四包一次安装。另以公开响应回放确认选装、回滚和 Agent 配套 Harness。未删除用户真实凭据 |
| AI-16 联合发布 | 逐仓审核，记录版本、提交与包摘要，安装包与正式通道分别核验 | 首批 14 仓、第二批 6 仓、第三批和第四批各 4 仓，第五批 5 仓，第六批 4 仓，第七批 2 仓，第八批 3 仓。第八批完整复跑 29 项安装验收、46 项组件、21 项平台测试通过。图片专项沿用第二批记录。正式版已核验公开下载、全新安装、从 1.0.1 升级和三种手动卸载操作 |

### 稳定版回归门槛

以 [LLM 0.51.0 已发布的宿主测试](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/57ac017/tests/integration/CMakeLists.txt) 为用例基线。重建测试入口时保留功能场景，去掉旧页签定位和旧包升级假设。不能将旧版通过次数换算为本版通过率。

- 会话和上下文需覆盖首发、重试、切换、标题、归档、搜索、目录树、排序、统计、报告、脱敏诊断、摘要、图片和资料重用。
- Agent 和执行需覆盖计划审核、提问、委派、团队、技能、目标、工作流、检查点、定时任务、提醒和日历。启动后不能重播旧审批。
- 文件需覆盖原有媒体和文本预览、查找、只读差异、目录引用、受控片段与工件回看。CSV/TSV 表格、HTML/Office 专用预览、文件写入编辑继续延期。
- 安装需覆盖全新配置、缺少必需包、取消勾选压缩、仓库身份变化、预览后篡改、回滚、退役、普通卸载与完全卸载。平台不保存任何 AI 模块 ID 特判。

### 已执行的工作台验收

在独立配置目录使用工作台实际桌面与扩展管理 DLL 导入本地安装包，使用本机 WSL 模型。先安装 LLM 和三个配套包，禁用压缩后连续问答两轮。随后安装 Files、Materials 和配套 Harness 的 Agent，验证第三轮由 Agent 返回。停用 Harness 后保留基础入口。依次停用和重新启用 UI、Session、LLM，确认箭头消失并恢复。关闭宿主后启动另一进程，从侧栏重开会话，三轮均可回看。

该记录仅对应上述场景。执行脚本、测试参数与前置条件见 [安装测试](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/8cf3ebf064f4e1986c7d31759be38db44cdb2558/tests/integration/start)。

## 专项 PR 索引

第三至第八批由 `03pie` 提交，`03PIE-Eve` 记录自动审查结论并保留合并提交。Contracts、Session、UI 与 Compaction 分别合入各自的 `main`。LLM、Agent 和 Harness 增量先合入工作台契约 7 专项分支，随 [Agent #15](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/15)、[LLM #50](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/50) 和 [Harness #7](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/7) 统一切换。

| 能力 | Contracts | Session | UI | LLM 专项分支 |
| --- | --- | --- | --- | --- |
| 只读原文留存和单次节录 | [#1](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/1) | [#1](https://github.com/03PIE-Eve/Loom-AI-Session/pull/1) | [#1](https://github.com/03PIE-Eve/Loom-AI-UI/pull/1) | [联调提交](https://github.com/03PIE-Eve/Loom-AI-LLM/commit/3dffdcaa1afe9f4f9019c95489f96f81e47e53b0) |
| 计划审核与只读预览验收 | [#2](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/2) | [#2](https://github.com/03PIE-Eve/Loom-AI-Session/pull/2) | [#2](https://github.com/03PIE-Eve/Loom-AI-UI/pull/2) | [#51](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/51) |
| 会话检索和模型发现 | [#3](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/3) | [#3](https://github.com/03PIE-Eve/Loom-AI-Session/pull/3) | [#3](https://github.com/03PIE-Eve/Loom-AI-UI/pull/3) | [#52](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/52) |
| 原任务重试和配套升级验收 | [#4](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/4) | [#4](https://github.com/03PIE-Eve/Loom-AI-Session/pull/4) | [#4](https://github.com/03PIE-Eve/Loom-AI-UI/pull/4) | [#53](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/53) |
| 自动压缩授权和[压缩计量 #1](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/1) | [#5](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/5) | [#5](https://github.com/03PIE-Eve/Loom-AI-Session/pull/5) | [#5](https://github.com/03PIE-Eve/Loom-AI-UI/pull/5) | [#54](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/54) |
| 检索技能、目标审批和周期执行 | [#6](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/6) | [#6](https://github.com/03PIE-Eve/Loom-AI-Session/pull/6) | [#6](https://github.com/03PIE-Eve/Loom-AI-UI/pull/6) | [#55](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/55) |
| 目录引用、资料快照和网关清理隔离测试 | [#7](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/7) | [#7](https://github.com/03PIE-Eve/Loom-AI-Session/pull/7) | [#7](https://github.com/03PIE-Eve/Loom-AI-UI/pull/7) | [#56](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/56) |
| 文件审阅与[检索留存授权 #8](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/8) | [#8](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/8) | [#8](https://github.com/03PIE-Eve/Loom-AI-Session/pull/8) | [#8](https://github.com/03PIE-Eve/Loom-AI-UI/pull/8) | [#57](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/57) |

第六批包含 [Loom SDK #94](https://github.com/03PIE-Eve/Loom/pull/94)、[Session #9](https://github.com/03PIE-Eve/Loom-AI-Session/pull/9)、[Agent #16](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/16)、[Harness #9](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/9) 和 [LLM 安装验收 #58](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/58)。

第七批包含 [Session #10](https://github.com/03PIE-Eve/Loom-AI-Session/pull/10)、[UI #9](https://github.com/03PIE-Eve/Loom-AI-UI/pull/9) 和 [LLM 安装验收 #59](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/59)。额外验收发现并在第八批修复了两处行为，分别是 Agent 退役显示为用户取消、自动压缩准备期无法点击停止。详情见[验收记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-7.md)。

第八批包含 [Contracts #9](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/9)、[Session #11](https://github.com/03PIE-Eve/Loom-AI-Session/pull/11)、[UI #10](https://github.com/03PIE-Eve/Loom-AI-UI/pull/10)、[LLM 安装验收 #60](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/60) 及平台配置清理 [Loom #97](https://github.com/03PIE-Eve/Loom/pull/97)。[复测记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-8.md)区分真实推理、合成回环、隔离卸载和未核验项目。

### 工作台契约切换

下列插件保留原草稿提交，由 `03pie` 发起合入 `main` 的 PR，`03PIE-Eve` 记录自动审查并保留合并提交。旧草稿和正式 PR 包含相同改动，不能重复计算。[Loom #98](https://github.com/03PIE-Eve/Loom/pull/98) 承接 [#84](https://github.com/03PIE-Eve/Loom/pull/84)，合入时保留官网同期更新。[Runtime Logs #3](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/3) 补齐正式包发行说明。

| 仓库 | 初始草稿 | 主分支 PR | 范围 |
| --- | --- | --- | --- |
| Loom-Desktop-Ela | [#5](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/5) | [#6](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/6) | 将概述改为开始页并接入可选会话视图 |
| Loom-Workspace-Extensions | [#3](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/3) | [#4](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/4) | 在安装预览中解析、复核和提交配套包 |
| Loom-Language-zh-CN | [#3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/pull/3) | [#4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/pull/4) | 更新开始页、配套安装与错误提示翻译 |
| Loom-Runtime-Logs | [#1](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/1) | [#2](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/2) | 按工作台契约 7 重建运行日志服务 |
| Loom-AI-Agent | [#15](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/15) | [#17](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/17) | 以独立契约构建 Wuwe Agent，配套安装 Harness |
| Loom-AI-Harness | [#7](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/7) | [#10](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/10) | 按工作台契约 7 独立构建和发布 Harness |
| Loom-AI-Tool-Files | [#1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/1) | [#2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/2) | 将只读 Files 接入独立业务契约与发行清单 |
| Loom-AI-Tool-Materials | [#1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/1) | [#2](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/2) | 按工作台契约 7 构建不可变资料工具 |
| Loom-AI-LLM | [#50](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/50) | [#61](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/61) | 将 LLM 拆分为模型网关并迁移真实宿主验收 |

新建的 [UI](https://github.com/03PIE-Eve/Loom-AI-UI)、[Session](https://github.com/03PIE-Eve/Loom-AI-Session)、[Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction) 和 [Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) 通过 `main` 初始化，按前述增量 PR 独立审查和发布。
