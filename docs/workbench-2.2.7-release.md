# Loom 2.2.7 插件管理与发行验收

2026-12-20 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [专项](plugin-management.md) · [路线图](roadmap.md)

[完整安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.7/Loom-2.2.7-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.7/Loom-2.2.7-windows-x64-setup.exe.sha256) · [简体中文 1.0.4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.4/community.pluginruntime.language.zh-cn-1.0.4.pluginpkg) · [升级与回退](windows-installer.md#从-226-升级)

[工作台 2.2.7](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.7) 包含[Ela 桌面 2.2.9](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.9)、[工作区扩展管理器 2.2.2](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.2)和[运行日志 2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0)。安装器未作 Authenticode 签名。发布后重新下载的安装器 SHA-256 为 `cd4a16df1ee923bc1a5986a8e18e425d9671c836dc0fbfb4285bc51318018c44`。简体中文语言包独立安装，AI 套件和通用服务仍按需安装。

## 安装后手验

1. 先备份并从系统托盘退出 Loom，使用完整安装器升级。重开原工作区，核对三个预装角色、已有插件、开关和配置。遇到旧版更新 `12002` 时直接使用上面的完整安装器。
2. 在开始页 **未安装** 中选择简体中文，或点 **＋** 从本地导入。已安装旧版时可在详情页更新。选择中文后从托盘退出重开。默认目录中 10 项有可核验的在线描述，另外 5 个通用服务走本地导入。
3. 在右上角的设置勾选 **应用图标与文件夹**。拖动一个应用到另一个应用，检查搜索成员、移入、移出、重命名、关闭重开和解散。整理时安装记录、启用状态与实例数应保持不变。返回卡片后检查放大镜、添加、刷新、时间排序和已安装开关。
4. 有更新时，在文件夹菜单选择 **审阅整组更新**。默认不勾选。对照每个成员的版本、来源与生效方式。只有可以独立换版且当前空闲的成员能被“只选当前可热更新”选中。跨版本恢复后，已安装目标完整且仍需重启时不再显示缺包。
5. 需要测试组合时使用独立 Windows 测试账户和工作区。首次联装后勾选整理新应用，展开文件夹，选择 **管理组合**。核对选择、顺序、保留原因和完成数量。有明确服务依赖时，先停消费者，先启提供者。安装配套关系本身不决定启动顺序。停止后保留已经完成的项目。重新打开工作台核对实际状态。
6. 旧包、手动安装、单独接管与预装角色受保护。组合卸载只对已确认的可移除成员清除本工作区引用和包。共享包至多停用本工作区，业务数据保留。测试前另存需要保留的设置。只有失效引用且确定不再恢复时，才在单项入口使用 **移除工作区引用**。

## 主线与交付

| 仓库与提交 | 已核验的结果 |
| --- | --- |
| [Loom #152](https://github.com/03PIE-Eve/Loom/pull/152) · [`385307e7`](https://github.com/03PIE-Eve/Loom/commit/385307e7ce26623a0a23015e124a70f3c2682a089869b105cf0a730162d10fa4) | [GCC 与 MSVC](https://github.com/03PIE-Eve/Loom/actions/runs/50667899391) 各 512/512。Linux 466 项正常退出，46 项与故障保留基线一致。两平台 20 组生命周期回放一致 |
| [管理器 #10](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/10) · [`76506e8f`](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/commit/76506e8f28cad98a643d96bb7122165c3db8ddd8) | [Windows 8/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50671600074)，包括联装、单包生命周期、卸载、离线目录与下载重试 |
| [Ela #23](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/23) · [`739ad877`](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/739ad877da1cdb21e116a275d45cb0b50581f813) | [Windows 249/249](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50671606502)，含文件夹、分项更新、启停、卸载、窄窗口与高 DPI |
| [简体中文 #6](https://github.com/03PIE-Eve/Loom-Language-zh-CN/pull/6) · [`1cc72a37`](https://github.com/03PIE-Eve/Loom-Language-zh-CN/commit/1cc72a37ec8dd7ccb6269105b33b2b478a77e5b2) | [Windows 制品](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/50667987976)与五份译表核对。1,033 个英文键和数字占位符匹配。Linux Qt 另验 24 项语言安装、恢复和清理 |
| [工作台 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.7) · [`385307e7`](https://github.com/03PIE-Eve/Loom/commit/385307e7ce26623a0a23015e124a70f3c2682a089869b105cf0a730162d10fa4) | [自动构建](https://github.com/03PIE-Eve/Loom/actions/runs/50667899418)与[正式构建](https://github.com/03PIE-Eve/Loom/actions/runs/50667910543)各 73/73。[SDK 文件复核](runtime-release-review.md#workbench-sdk-227) |
| [Windows 旧档案与桌面菜单](https://github.com/03PIE-Eve/Loom/actions/runs/50667993665) | 4 个隔离档案，19 个独立进程。另对 4 项桌面偏好各重跑 10 次。确认页和完成页共 6 张截图保存在 `single-extension-evidence` |
| [源码联装与私有演练](https://github.com/03PIE-Eve/Loom/actions/runs/50667981122) | 宿主 28、桌面 249、管理器 8、日志 11，共 296。Qt 容量检查、三组卸载恢复各 100 次、短时启动检查通过。私有安装演练编号 2.2.8 只用于隔离测试 |

[逐项验收、失败与复验记录](plugin-management-validation.md)保留历史基线。Windows 的迁移档案由 2.2.6 SDK 创建和回读。第一份使用尚未保存配置的空工作区，第二份保留自定义设置、一个启用实例和一个停用实例。新目录不会接管旧包。在新档案中，两个测试 DLL 通过真实桌面和管理器完成停用、重新启用、卸载和重开。未运行用户的生产档案。

Linux Qt 5.15.2 另用隔离测试模块验证中英文界面。旧安装、单项接管、其他工作区共享、确认前归属变化、文件夹调整和用户停止共 6 种情况各跑两种语言。共享包只停用本工作区，原包和另一工作区的配置未变。测试发现只选共享包时按钮曾误写“确认移除”。修复后，按钮显示“停用”，混选可卸载项时仍需确认移除。[桌面回归用例](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/739ad877da1cdb21e116a275d45cb0b50581f813/tests/extension_online.cpp)

### 正式插件联装

[合并前的 Windows 验证](https://github.com/03PIE-Eve/Loom/actions/runs/50664875023)另加四个独立进程。宿主使用本次合并的代码，只在隔离分支扩展了测试和测试启动脚本。用 SHA-256 比对 [Agent 0.26.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.26.0) 和 [Harness 0.18.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.18.0) 的正式归档。此组未安装 LLM，不验证推理。

1. 在空工作区从本地包联装，检查必需配套及两项的实际版本、包摘要。各有一个运行实例。
2. 从桌面菜单停用，两项都保留配置，运行实例为零。
3. 退出重开后仍停用。再次启用，两项各恢复一个实例。确认整组卸载后两项从目录消失。
4. 再次打开，核对两项均无安装记录、实例及工作区引用。没有调用业务数据清理。

## 热更新复验

[本轮 Windows 验证](https://github.com/03PIE-Eve/Loom/actions/runs/50673453062)使用上述宿主与正式预装角色、[Materials 0.6.0 正式包](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0)和 Harness 0.18.0。复用[既有测试](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/blob/6aa7c2557097416cd2c994c446f765d6aabdffe3/tests/hot_update/verify.ps1)，只在临时工作区把管理器和桌面输入换成正式版 2.2.2 与 2.2.9。两组共 6 个阶段通过，另检验 13 种失真记录都被拒绝。

- 0.5.0 已驻留时，升级前两组均预告需要重开。安装 0.6.0 后旧进程仍运行 0.5.0。退出重开才使用 0.6.0。
- 0.6.0 → 隔离版 0.6.1 在同一进程切换 DLL，验证繁忙等待、取消、旧引用退役和消费者重新绑定。故障版本 0.6.2 激活失败后恢复 0.6.1，重开仍读回 0.6.1。两个隔离版本均未发布。Harness 的资料来源使用内存夹具。
- 当前 14 个可选原生插件中，只有 Materials 0.6.0 声明 `replaceWhenIdle`。筛选按两代能力、实际影响、空闲状态和配套约束判定。[策略表](plugin-management.md#哪些插件可以热更新)

[第一次复验](https://github.com/03PIE-Eve/Loom/actions/runs/50672601960)的 6 个操作阶段均返回成功，汇总却失败。脚本只预期两条重启预告，遗漏了两组各自检查降级时产生的预告。改为按每组的首次迁移、在线换版与重开分别要求 1、1、0 条，并校验版本摘要、等待状态和阶段顺序。用原始回执验证，18 种删除、替换或重复记录的样本均被拒绝。随后用同一份工作台和插件代码重新执行全流程，以后一次结果为准。

## 安装与恢复

[正式安装候选](https://github.com/03PIE-Eve/Loom/actions/runs/50672592266)通过 27/27。按公开版本重新下载三份预装角色包。Windows 普通临时账户的安装与恢复记录如下。另将 100 组、每组 1,000 步的生命周期输入各运行两遍，和同提交 Linux 回放逐条匹配，意外保留为零。

| 模式 | 检查结果 |
| --- | --- |
| 全新安装 | 6/6。打开、损坏拒绝、重装修复、保留配置卸载、重装重开和最终卸载。另核对取消、保留、删除选择 |
| [2.2.6](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.6) 托管升级 | 9/9。备份、保留升级、打开、损坏拒绝、修复、保留卸载、阻止直接降级、回退重开和最终卸载 |

复核两份归档的恢复记录、配置及草稿摘要、三个预装包与实际加载的 DLL。回退后三个模块均与 2.2.6 正式基线相同。只使用临时数据，个人设备体验留给上面的手验。正式长稳与真实 LLM 测试继续暂缓。

## 正式附件

[工作台](https://github.com/03PIE-Eve/Loom/actions/runs/50673459286)、[开发用 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50669222562)、[管理器](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50672193371)、[Ela](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50672516456) 和[简体中文](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/50668117697)通过各仓发布流程交接。公开发行均不可变，10 个附件重新下载后与候选逐字节相同。

| 下载 | 字节 | SHA-256 |
| --- | ---: | --- |
| [Loom-2.2.7-windows-x64-setup.exe](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.7/Loom-2.2.7-windows-x64-setup.exe) | 14,858,719 | `cd4a16df1ee923bc1a5986a8e18e425d9671c836dc0fbfb4285bc51318018c44` |
| [Loom-2.2.7-windows-x64-setup.exe.sha256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.7/Loom-2.2.7-windows-x64-setup.exe.sha256) | 100 | `e0f2df1cdd5952b43a0ed0e997a00a5dfde6ec74f6a4008133685612ede17438` |
| [platform-release.json](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.7/platform-release.json) | 271 | `d7f0043efc4706cb2ef89767e7e3ecbeb0912b60f2f331901dae77eaf176557e` |
| [community.pluginruntime.language.zh-cn-1.0.4.pluginpkg](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.4/community.pluginruntime.language.zh-cn-1.0.4.pluginpkg) | 35,870 | `4e5fe91389612e84326aa19e9e4fe2fc5db9c82583bcaba0839dd34ef8227fe0` |
| [plugin-release.json](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.4/plugin-release.json) | 340 | `4f3f02877a3ac27c53e6bb409de58e49955b72a4bf8ff55bb5434506de60a779` |
| [plugin_runtime_workspace_extensions.pluginpkg](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/download/v2.2.2/plugin_runtime_workspace_extensions.pluginpkg) | 286,449 | `36e21a340772347d8b2484a57c1eea7203f46edba2725cafc9e599492697172f` |
| [plugin-release.json](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/download/v2.2.2/plugin-release.json) | 348 | `f597db052cdf5dff95152186c5a7861f36756155f0853100e96636b30684e074` |
| [plugin_runtime_desktop.pluginpkg](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.9/plugin_runtime_desktop.pluginpkg) | 1,659,315 | `42545fadf9477bf9953a07b9a93f55dee784aa65ee888601a54d0166bd7bacd8` |
| [plugin-release.json](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.9/plugin-release.json) | 322 | `f9c4a2aaec1a364b13fd6f173d6391a067fce87370ff694a3934436bae6ef043` |
| [Workbench-SDK-2.2.7-windows-x64.zip](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.7/Workbench-SDK-2.2.7-windows-x64.zip) | 9,309,150 | `867150bc44a06a3b73d004b44ab3474dff25ff08ec7acfe78d44e749b4024a3c` |

在 Linux Qt 上分别使用管理器 2.2.1、2.2.2 的查询和校验代码重放公开发行响应。四项更新均从上一版识别到新版，同版不重复提示。对工作台、管理器、桌面及语言包的真实文件各验 11 项下载行为，覆盖最后一个字节前超时、两次重试、取消、截断、长度或摘要不符及已有文件保护。44/44 通过。受控网络回放不代表用户到 GitHub 的实际线路质量。

[上一版下载超时与进度修复](workbench-2.2.6-release.md) · [发布后补测与复核](runtime-release-review.md#发布后补测与复核)
