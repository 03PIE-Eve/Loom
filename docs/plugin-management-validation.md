# 插件管理专项验收记录

2026-12-21 更新 · [实施方案](plugin-management.md) · [专项 #146](https://github.com/03PIE-Eve/Loom/issues/146)

本次核对工作台契约 9。Windows 实包测试使用干净的临时档案。所有重启均指退出并重开工作台。未启动模型服务，未执行正式长稳，未操作用户的安装目录。

## 2.2.8 主线验收

[三项可选服务](idle-service-updates.md)和[资料工具](materials-hot-update.md)完成同进程切换与失败恢复。[工作台回归](workbench-2.2.8-release.md)复核旧档案、原生单包、组合确认和安装器。下文的历史策略数量按各自的发行时间计算。

使用 Ela 2.2.9 与管理器 2.2.2 源码重放 15 个登记项的公开发行响应。前后各有 10 项匹配在线描述和已验证的包，5 项仍从本地导入。与 2.2.7 发行后的清单相比，仅 Tool Files、Compaction 和 Observability 三个包的摘要改变。逐包检查 14 个原生 DLL、1 个语言包和 4 条配套声明。Compaction 0.6.1 仍位于 LLM 1.6.0 可选范围 `[0.6.0, 0.7.0)`。此项为离线目录回放，不调用真实模型。已登记的原生包中有 4 个可空闲换版、6 个要求重启、4 个仅支持原镜像重建。见[逐包策略](plugin-management.md#哪些插件可以热更新)。

## 2.2.7 主线验收

[正式构建、逐项结果与安装器恢复](workbench-2.2.7-release.md) · [升级与回退](windows-installer.md#从-226-升级) · [手验路径](workbench-2.2.7-release.md#安装后手验)

| 范围 | 已核对 | 证据边界 |
| --- | --- | --- |
| PM-01 至 PM-03 | 9 个单包进程。用正式 AI UI 0.14.2、0.14.3 和简体中文 1.0.0、1.0.3 核对加载、停用换版、撤回、保留配置后恢复、移除引用、清除当前工作区设置和语言切换 | Windows 真实包。重启预告按驻留状态核对。未调用模型 |
| PM-04 至 PM-06 | 卡片和应用布局、嵌套成员搜索、拖放、联装整理、默认目录、更新逐项选择及重试。重新核对 15 项公开发行，10 项可在线审阅，另 5 项本地导入 | 真实管理器及桌面代码，模拟可控的更新状态。实际在线换代范围见 [Materials 试点](materials-hot-update.md) |
| PM-07 | 检查入口、安装批次、用户接管、服务顺序、共享工作区、未保存编辑、停止、磁盘失败和恢复。双 DLL 在真实桌面菜单执行停用、启用、移除并重开核对 | 宿主用隔离目录和内核验证故障。Windows 组合用无业务副作用的测试模块，留存三组确认页及结果页 |
| PM-08 | 两份 2.2.6 档案均由旧 SDK 建立和回读，覆盖首开空工作区及持久化的启用与停用实例、配置值、语言选择。新旧安装器走全新、升级、修复、回退、重装 | 随机档案和普通 Windows 临时用户。未使用个人数据，未做个人电脑手验、正式长稳或真实推理 |

### 问题与复验

- [宿主测试](../src/host/workspace/suite_test.cpp)覆盖三层服务的正反向顺序、循环、单独接管、外部消费者、旧回执、部分共享、写入失败、取消与中断。仅在临时目录运行。离线工作区单独登记中间服务时，保留其提供者和必需配套。只有不再被使用的可选项可以移除。
- [管理器首轮](https://github.com/03PIE-Eve/Loom/actions/runs/50653430167)通过 7/8。`extensions.offline_catalog` 的异常翻译用例把本地安装回执算入模拟发行摘要，提前触发身份拒绝。已用 Qt 5.15.2 复现，排除本地字段后通过原有无效翻译检查。另断言损坏或缺少安装回执不会授权写入。
- [首轮旧档案迁移](https://github.com/03PIE-Eve/Loom/actions/runs/50654985651)通过管理器、桌面和前 9 个单包阶段。首次打开旧安装目录和空工作区时，宿主将默认空目标当作未保存的用户修改，拒绝显示成员保留原因。`platform.host_suite` 本地复现后修复。没有配置文件时只接受与空目标完全一致的内容，未保存的自定义目标仍拒绝。探针保留错误阶段与原始消息。
- [首次菜单实测](https://github.com/03PIE-Eve/Loom/actions/runs/50657300553)停用时未交付完整回执。[保留现场复验](https://github.com/03PIE-Eve/Loom/actions/runs/50659657750)显示 `suite.start` 阶段为 0/2，两个实例仍运行，修订仍为 1。宿主复核时把自己受理的任务误判为竞争操作。用 Qt 5.15.2 和实际管理器复现后，将工作台就绪检查与新操作互斥分开。增加执行中拒绝角色切换、两步之间拒绝插入单项、停止后重新开放的检查，保留过期确认和写入失败用例。
- [迁移脚本](../tools/test-single-extension.ps1)使用固定 SHA-256 的 [2.2.6 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.6) 写入语言选择和双 DLL 旧档案。分别构造尚无配置文件的空工作区和带启停状态及自定义配置的工作区。新宿主保留来源不明的成员。升级语言后用旧目录实现回读，再以独立档案验证相同 DLL 的新联装、停用、再启用、卸载和重开。该测试不访问用户的生产档案。

## 2.2.6 更新下载

[工作台 2.2.6](workbench-2.2.6-release.md) 将[管理器 #11](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/11) 和[桌面 #24](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/24)一并交付。Windows 原生传输试验在最后一个字节前暂停，触发 12002，随后传完所有声明字节并保持连接。客户端应在连接仍打开时完成校验。另测超时次数上限、取消、重定向限制、错误摘要和原文件保留。

自动重试只覆盖安装器和插件文件下载。每次都重新取得发行地址的可信重定向，并重新计算摘要。只有通过校验的文件才可交接，安装和工作区变更不会自动重放。保留引用恢复问题在后续 2.2.7 解决。

## 2.2.5 发行复核

[正式安装器与配套包](workbench-2.2.5-release.md)使用 Ela 2.2.7、运行日志与工作区扩展管理器 2.2.0。正式版与对照版结果分开记录，保留下方 2.2.4 基线。

- 将[原始清单](#现有可选包)中的 Materials 0.5.0 换为 [0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0)，归档 SHA-256 为 `b41b9ac03fadd9cb77ff1de7a1c1e4c53d54641358144a738ce4093d4ac65053`。核对最新正式附件、包内 DLL 摘要和契约，再用 2.2.5 的 `readPresentation` 与 `installedUpdateMode` 验证。14 个可选原生包中，8 个为 `restartOnly`、5 个为 `recreate`，仅 Materials 声明 `replaceWhenIdle`。
- 0.5.0 与 0.6.0 之间双向切换均返回 `OnRestart`。为 0.6.0 构造版本递增、DLL 不同、其余声明不变的测试清单时，判定为 `WhenIdle`。仅改新包声明无法让其余 13 个已驻留的旧包热更新。以上属于清单判定。[Windows DLL 实测](materials-hot-update.md#正式版验收)使用 0.6.0 正式包和两个隔离后继包。
- **正式管理器的扩展场景未通过。** [2.2.5 补充单包测试](https://github.com/03PIE-Eve/Loom/actions/runs/50629272643)使用 UI 0.14.2 和 0.14.3。直接更新时状态为 `pending=1 missing=0`。卸载保留工作区引用，同一进程装入另一版本后，清单报 `pending=1 missing=1`。本轮停在第二阶段。[2.2.4 历史测试](https://github.com/03PIE-Eve/Loom/actions/runs/50612804832)使用相同的测试代码，27 条 `SINGLE` 输出逐条一致。预览仍可能未预告重启。
- 管理器 2.2.0 将已卸载的旧工厂不可用也计为缺包。**优先直接更新**。若已恢复且同时收到缺包和待重启提示，先从托盘退出并重开，核对实际版本。若重开仍缺包，请检查文件与日志，勿直接清除数据。
- [重开诊断](https://github.com/03PIE-Eve/Loom/actions/runs/50630801468)只让诊断脚本在报错后继续用同一档案执行后续进程，保留全部原断言和失败状态。重开后读回 `inventory=0.14.3 resident=0.14.3 instances=1 pending=0 missing=0`。其余七个阶段全部通过。诊断合计 8/9，`update` 仍为失败。
- [管理器单变量对照](https://github.com/03PIE-Eve/Loom/actions/runs/50630506572)保持工作台与桌面不变，单独替换成 [#10](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/10) 的 `19365e9`。九个进程阶段全部通过，覆盖 UI 更新与卸载、中文包 1.0.0 和 1.0.3 的切换与清理。对照版未随 2.2.5 发布。

## Windows 正式包与候选对照

以下为 2.2.4 期间的历史记录。最新结论见 [2.2.7 主线验收](#227-主线验收)。

Loom 2.2.4、Ela 2.2.7、Runtime Logs 2.2.0，比较 Workspace Extensions 2.2.0 与候选管理器。使用同一组已核验的归档，分别创建独立档案。每一行均通过管理器和工作台读回，AI UI 的驻留版本另由输出源核对。

| 场景 | 预期与实测 |
| --- | --- |
| AI UI 0.14.2 首装、同包重装、停用与再启用 | 单个实例，无待重启。重复安装不多建实例或重置禁用意图 |
| 0.14.2 已驻留，更新至 0.14.3 | 发布版预览 `pending=0`，提交后已安装 0.14.3，驻留 0.14.2，`pending=1`。候选预览已正确显示需要重启 |
| 已停用但 0.14.2 仍驻留 | 安装 0.14.3 要求重开，保留停用。退回 0.14.2 后撤销待重启且仍停用。单独启用后只有一个配置实例 |
| 保留引用卸载，原进程再装 0.14.3 | 正式版和早期候选均同时标记缺包和待重启。修复后已装 0.14.3、驻留 0.14.2、配置实例 1、`pending=1`、`missing=0`。重开后驻留 0.14.3，`pending=0` |
| 损坏包和失效确认 | 错误归档、篡改待生效标记和重复旧确认均拒绝。失败时原版本仍能读回 |
| 重启前恢复到 0.14.2 | 已安装和驻留版本再次相同，待重启标记消失。再升到 0.14.3，退出并重开后实际驻留 0.14.3，标记消失 |
| 普通卸载、移除引用、恢复与清空设置 | 保留设置时缺包引用可见，允许重新安装复用或显式移除。移除后重开不复现。清空工作区设置后没有对应条目 |
| 简体中文 1.0.0 → 1.0.3 | 未选中时安装无需重启。启用后再撤销可消除等待。已选中文时更新真实翻译内容，候选提示重启，重开后 1.0.3 为当前语言 |
| 最终清点 | 移除语言包并重开，管理器只列出内置角色，AI UI 不再驻留 |

[正式角色对照](https://github.com/03PIE-Eve/Loom/actions/runs/50601791581) 和 [候选管理器复验](https://github.com/03PIE-Eve/Loom/actions/runs/50604534239) 各跑通 9 个跨进程阶段和 72 项 SDK 验收。候选取 `2f806e4`，另通过 8 项管理器测试。基线保留原始预告差异，不能计为预告正确。

### 扩展对照和缺包误报

新增 `update-disabled-resident` 和 `restore-newer-over-resident`，分别覆盖停用时更新、保留配置卸载后在同一进程装入另一版本。扩展后的探针仍使用 9 个进程阶段。历史记录的 9/9 只说明当时的用例通过。

- [正式版](https://github.com/03PIE-Eve/Loom/actions/runs/50612804832)和[仅修正预告的管理器](https://github.com/03PIE-Eve/Loom/actions/runs/50612802259)均在第二阶段停止。前者没有预告重启，后者预告正确。两者提交后均返回 `inventory=0.14.3 resident=0.14.2 instances=1 pending=1 missing=1`。
- 旧工厂因卸载而不可用，不能据此断定新安装的包已丢失。保留宿主对旧代的限制。管理器按目标文件、换版计划和可用性投影状态。真实 DLL 夹具在[修复前 7/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50613881585)重现，[修复后 8/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50613955799)通过。移走新包的 `module.json` 后只显示修复。文件恢复后只显示待切换。再次卸载保留引用，显式移除后清单为空。
- [更新管理器后的实包验证](https://github.com/03PIE-Eve/Loom/actions/runs/50613958041)固定管理器 `19365e9` 和桌面 `ecc8cc7`。9 个阶段全部通过。原进程恢复后的读数为 `inventory=0.14.3 resident=0.14.2 instances=1 pending=1 missing=0`，后续新进程的读数为 `inventory=0.14.3 resident=0.14.3 instances=1 pending=0 missing=0`。

## 测试夹具和界面

| 层次 | 检查和结果 |
| --- | --- |
| 管理器 · Windows | [修复前 7/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50601110020) 在更新前缺少重启预告。[修复后 8/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50601536086)。[配套成员保护](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50613155512)验证管理器重新挂载、单独启停和移除主包、保留手动安装的停用成员及取消选中的已装可选项。真实测试 DLL 另覆盖空闲换代影响、旧快照、文件写入失败、其他工作台阻止清理、清理回调失败重试、保留无关配置与未登记工作区 |
| 桌面 · Windows | [247/247](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50615137759) 覆盖目录、联装后自选分组、文件夹、分组更新、键盘和高分屏。该轮桌面提交为 `e3ba758`。混合组合使用模拟管理器，验证选择、顺序和回执，不推断实际 AI 支持热换 |
| 语言包 | [Windows 构建](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/50615143184)的 1.0.4 候选发行描述为契约 9、平台 `any`。归档 SHA-256 为 `f2278b4f100b6da04f9c25f97cdf0c86ca34ea5f1d7762c088f6ae7bf5c97b50`。5 份翻译表与源码一致。包内 778/778 个当前桌面英文键均有简体中文翻译且数字占位符一致。另在 Linux 目录中，用 1.0.0 至 1.0.3 四个正式语言包验证 21 个步骤 |
| Linux Core | `core-gcc-debug`，独立构建，511/511。只覆盖可移植路径 |
| Linux Qt 5.15.2 | 原生首页 100%、150%、200% 各 12 项通过（含 QtTest 初始化和清理）。XCB 复验目录、组更新、单项与并行更新、在线来源、详情、功能、变更记录、偏好文件和语言包。使用真实界面与隔离测试清单 |
| 已知差异 | Linux XCB 的输出通道键盘检查在 v2.2.7 与候选的 100%、150% 缩放均失败。Qt 返回角色 `ComboBox`，控件名称为 `Output Channel`，无障碍名称和值均为 `All Channels`。Windows 对应用例通过。未放宽断言 |
| 网页演练 | 81 项离线交互检查，包括 320 至 1660 像素宽度。热更新清单单列正式包声明。混合更新、组合启停、卸载保护和重启使用模拟数据。无模型请求或系统安装操作 |

### 目录、来源和联装后整理

- 基于真实发布信息和包摘要回放管理器的发行查询与桌面匹配。登记的 10 个在线仓库用 `/releases/latest` 查询。9 个 AI 相关包逐项核对模块、发布仓库编号、大小和摘要。普通搜索仍能列出 AI UI 0.14.2 与 0.14.3。旧逻辑把两条正常历史版本当作重复候选，导致默认入口无可用版本。
- 中文包 1.0.3 的线上描述声明契约 7。工作台 9 正确过滤后，可显式选择同一模块的本地语言包。核对身份和内容，禁止用目录重试覆盖并发安装。断网、来源不符和多义结果不能被当成成功。5 个平台服务在同一个多包仓库，仅提供按模块的本地导入。此项为元数据与归档回放，未逐个执行 15 个包。
- 联装成功后，桌面只为选中且本次新装的应用提供命名。命名前和确认时核验实际目录与原分组。检查取消、换版、预先分组、复用及不勾选可选项。取消命名不撤销安装。核对普通和 620 像素宽窗口，配套标题横排，长说明从首行开始。带更新仓库的本地文件仍显示本地来源，持有在线下载凭据时显示 GitHub。

### 跨仓验收

- [首次组合](https://github.com/03PIE-Eve/Loom/actions/runs/50600010075)在角色要求精确匹配 WorkbenchHost 2.2.0、构建树提供 2.2.4 时失败。未去掉版本检查。
- [指定 SDK 2.2.0 的三角色联调](https://github.com/03PIE-Eve/Loom/actions/runs/50607222273)固定日志 `038ec1f`、管理器 `82ac9f0` 和桌面 `1f943a0`。宿主集成 27/27，包含 `host.live_update` 的同进程换版、失败恢复和交接检查，另含恢复重复检查和 100 次角色重挂。在线换代使用专用测试 DLL。
- [Loom 2.2.4 与两个候选角色](https://github.com/03PIE-Eve/Loom/actions/runs/50608113467)固定管理器 `82ac9f0`、桌面 `8eddb38`，桌面 244/245。关闭后重开窗口的宽度断言失败，后面的单包阶段没有执行。原始偶发失败原因未确定。后续用 Windows 真实文件句柄复现短暂无法替换偏好文件，[原重试上限失败](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50610454635)，[修复后通过](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50610562881)。只对 Windows 的重命名错误做短时重试，保留外部修改。
- [目录修复后的双候选](https://github.com/03PIE-Eve/Loom/actions/runs/50611914696)在 2.2.4 宿主与 2.2.0 角色 SDK 下通过 SDK 72 项、管理器 8 项、桌面 245 项和首版单包 9 个阶段。窗口恢复、用户设置文件、临时文件占用和持续锁定各额外重复 10 次。
- [当前双候选与扩展后的单包探针](https://github.com/03PIE-Eve/Loom/actions/runs/50615145297)使用下方固定的管理器和桌面提交。SDK 72/72、管理器 8/8、桌面 247/247、9 个进程阶段均通过。4 项偏好和文件占用检查各额外通过 10 次。已停用仍驻留、卸载后装入不同版本两种场景均正确预告需要重开，缺包误报未再出现。
- [私有安装演练](https://github.com/03PIE-Eve/Loom/actions/runs/50611295573)使用普通 Windows 临时账户。正式版 2.2.4 作为基线，临时制作的 2.2.5 只验证安装程序的升级路径。独立解包核对测试证据、三个角色提交与文件摘要、两份恢复回执。全新安装和托管升级均能拒绝损坏包、修复、保留测试草稿和会话并完成卸载。升级另核对备份、阻止不兼容格式直接降级、用配套备份回退重开。该流水线未签发正式候选报告。
- [修复跨版本恢复后的演练](https://github.com/03PIE-Eve/Loom/actions/runs/50614142797)使用桌面 `ecc8cc7`。[当前三角色的完整复验](https://github.com/03PIE-Eve/Loom/actions/runs/50615147891)使用下方固定提交，27/27 集成全部通过，包含 `host.live_update`。两次均独立核对全新安装和托管升级回执、损坏修复后的三份归档摘要、回退后的三份 DLL 摘要及测试数据保留。当前 `source-integration-evidence` 归档 SHA-256 为 `bbe78529c7a409c56a962223be2afe04c7a7b5996292276aa0a25602131a96d8`。该校验只针对这次运行，构建结果不作为分发包。
- [源码回归](https://github.com/03PIE-Eve/Loom/actions/runs/50612807032)的 GCC、MSVC 和 [SDK 复验](https://github.com/03PIE-Eve/Loom/actions/runs/50612807022)通过。私有演练的 SDK 校验工具另通过 7 项本地单元测试，正式发布门禁不变。

## 现有可选包

本表保留 0.6.0 发布前的基线，供复核首次迁移和历史对照。用发布资产摘要核对包，对照 `package.json`、原生包 `module.json`、登记的模块和插件身份。表格链接到当时的具体版本，摘要取整个 `.pluginpkg`。实际发现入口由[桌面登记清单](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/e3ba758966c2d6f4feb9c56da4af4d53a74c2648/extension-catalog.json)维护。

| 模块 | 发行包 | 声明 | 入口 | SHA-256 |
| --- | --- | --- | --- | --- |
| community.pluginruntime.language.zh-cn | [1.0.3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3) | 语言资源 | 本地导入（线上声明契约 7） | `3e17ae0c4ac76a31b51d92eab9a65345603accdef8683e3383d4176d801b6958` |
| org.loom.ai.agent | [0.26.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.26.0) | `restartOnly` | 在线审阅 | `7700dce63b66a867d462a328fc8fa2ce12672770da7b0c3c772ff7523ae0ac21` |
| org.loom.ai.capability.bridge | [0.2.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.2.0) | `restartOnly` | 在线审阅 | `f6e08e2fd4718fe674bff9f1440df1258df1046e7f46037ab7a633e9132a99aa` |
| org.loom.ai.compaction | [0.6.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.0) | `restartOnly` | 在线审阅 | `ed3f0471e13719f806078193f5ad922e2e63cda52a971aa6c30c38c3384cb2b8` |
| org.loom.ai.harness | [0.18.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.18.0) | `restartOnly` | 在线审阅 | `670ca73e439e73945c7b806f17957efca3278520b4f1369b1b8292cf542e2210` |
| org.loom.ai.llm | [1.6.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.6.0) | `restartOnly` | 在线审阅 | `aa4f6d583aad523fab9383eb3b8708261f6c4f9218f82b7c2a99c670ff6caeb7` |
| org.loom.ai.session | [0.14.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.14.0) | `restartOnly` | 在线审阅 | `0ff258b796d7d70771a59c3abaf6b5676139294ef9e9754e58ad9f39f4d7914b` |
| org.loom.ai.tool.files | [0.10.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.0) | `restartOnly` | 在线审阅 | `667786dc4463af24d232a6ab8936adf7b217df37d247d88f271143649c053924` |
| org.loom.ai.tool.materials | [0.5.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.5.0) | `restartOnly` | 在线审阅 | `13f9a18e25ed8c942e59760a4085c2ad6d370a9ed509643d79187d8f1e09f875` |
| org.loom.ai.ui | [0.14.3](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.3) | `restartOnly` | 在线审阅 | `752d68b3a23aa6b492ec0d3919cd89f8bb5459c414713b4e3a9ac009eac1bbb1` |
| org.loom.platform.capability | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `25b4bc9c3f1dffda139e15b4cbc3d5d9b1acb6181e83a18ae6ba84c9db74ea4d` |
| org.loom.platform.observability | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `6f11090753fb19fb2333909d1af7f012257c31f8dea2078a9439b9112350a530` |
| org.loom.platform.permission | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `146145d18fbd459ea6980da9f8ed665229ab471d730fa66d684a22936f87d184` |
| org.loom.platform.storage | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `71df0c7bc9c78339655a43e822259b09a34b8dd0ad21acd8927b9a2e838d89fa` |
| org.loom.platform.task | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `33a2e81b537bdfe39b3732659c6669e80359726d1a19b6a69db7d8398d9428fe` |

这批基线中，9 个 AI 相关原生包为 `restartOnly`，5 个平台服务为 `recreate`。后者允许重建实例。两者在已有不同驻留镜像时都不能仅靠重建完成 DLL 热替换。这批样本没有 `replaceWhenIdle` 原生包。此判断来自声明与宿主规划实现，实际换版对照限于前文的 AI UI、语言包和另列的测试插件。

LLM 声明 UI 和 Session 必需、Compaction 可选。Agent 声明 Harness 必需。依赖由原入口按版本范围审阅。可选项、用户整理和已有安装记录不能证明删除权限。平台服务位于同一多包发布中，缺少可供当前在线流程核验的单模块发行描述，保留本地导入。

### 预装角色

这三个包按[预装清单](../app/plugin_workbench/bundles/default-plugins.json)分别核对角色、模块、插件、仓库、契约、DLL 与归档摘要。它们走[管理器的角色暂存路径](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/blob/19365e99ff527f44bf1f0feec6cb1333d7337ed6/workspace_extensions.cpp#L870)，不参与 14 个工作区原生包的换版计数。表中 Ela 是可独立更新的桌面版本。

| 角色 | 正式发行 | 归档 SHA-256 |
| --- | --- | --- |
| Run Logs | [2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0) | `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb` |
| Workspace Extensions | [2.2.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.0) | `087b49abf169deb353d5299f435b93ad8e8bfde7dc63fb3501b840d9b24a1098` |
| Ela Desktop | [2.2.7](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.7) | `2e771135e2eed40cde9d831eb3be081b7fd358ec7a63bd3b41a894ebdf1aef50` |

### 空闲换版的条件对照

用 14 个正式原生归档中的 `package.json` 调用 `readPresentation`，从 `module.json` 核对模块、版本、插件 ID 和 DLL 摘要。将结果交给契约 9 的 [installedUpdateMode](../contracts/workbench/package_compatibility.hpp)。该检查只读清单，没有将原生代码加载到 Linux。

| 输入 | 包级判定 |
| --- | --- |
| AI UI 0.14.2 和 0.14.3 两份真实归档 | 两个方向均为 `OnRestart`。升版时的 Windows 驻留变化见实包记录 |
| 各发行包与假设的更高版本、不同镜像 | 保留发布策略或只让目标版声明 `replaceWhenIdle`，14/14 均为 `OnRestart` |
| 假设新旧两版均声明 `replaceWhenIdle`，其他声明不变 | LLM 和 Agent 有配套声明，仍为 `OnRestart`。仅删除目标版配套声明会冲突。其余 12 项可通过这一步。任意变更交接方式或改成不匹配契约，12 项都返回 `Conflict` |

上述假设只用于区分两代声明与配套限制，未修改发行包。实际换代还要经过安装记录和驻留摘要核对、实例排空、服务交接和失败恢复。正式包的热换数量仍为 0。[专用 DLL 的集成检查](../tests/host/live/live_update.cpp)另查当前代、镜像摘要、服务调用返回值和实例来源。

### 试点候选 Materials

先考察 [Materials 0.5.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/blob/76cf85e6f505f0b55e21278cbe75daa8b64ed421/src/service.cpp)。读取仅消费调用方提供的已授权快照，服务代号随实例生成。无配套声明，无需模型即可验证读取和取消。正式包仍为 `restartOnly`。

- Linux Qt 5.15.2 使用 [Contracts 3.2.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/tree/3f30adb71339e13ea187e347de3cace7087556d8)，直接编译正式版服务源码和[现有契约测试](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/blob/76cf85e6f505f0b55e21278cbe75daa8b64ed421/tests/material_test.cpp)。验证合法读取、摘要不符、取消、旧引用失效和重新挂载。
- 独立 Core 夹具用同一份激活实现构造不同运行时定义。受影响的三个实例为根、发布服务的子实例和测试消费者。分别执行新代提交、候选激活失败后恢复。检查隔离发布、旧绑定失效、新代标识、读回内容与引用、停止静止和作用域释放。两个测试均通过。
- 上述两项仅验证 Core 及插件代码。随后用 [Materials #7](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/7) 和 [Loom #147](https://github.com/03PIE-Eve/Loom/pull/147) 验收真实 Windows DLL。原宿主因动态子树预检拒绝正式 Harness 场景。保留独立的订阅子实例后，影响范围由 15 个实例降至 3 个，直接组与 Harness 组均通过首次迁移、同进程换版及故障恢复、重开共 6 个阶段。
- [MAT-01 至 MAT-06 回执与复现](materials-hot-update.md)单列候选版本、实际 DLL 摘要及安装与在用版本。0.6.0 发布后的统计见[本轮复核](#225-发行复核)。

## 2.2.4 期间的复验输入

单包与私有升级两组自动验证使用同一份宿主源码、管理器和桌面。Loom 提交为 `6d36d114d018d04bfbbd4fc0d8d14601255df29950a707a4caeffc8ce1e8f76b`。日志角色用于三角色演练。

| 角色 | 固定提交 |
| --- | --- |
| `runtime-logs` | `038ec1fdc665481a7ddc4b9bf9f8f5c2d0fea877` |
| `workspace-extensions` | `19365e99ff527f44bf1f0feec6cb1333d7337ed6` |
| `desktop` | `e3ba758966c2d6f4feb9c56da4af4d53a74c2648` |

## 复验入口

在 Windows x64 使用 MSVC 与 Qt 5.15.2。公共 SDK 为 1.0.0，工作台契约 9。历史 2.2.7 的 19 进程结果对应[当时的主线](workbench-2.2.7-release.md#主线与交付)。当前脚本与原地换版测试共用[预装角色版本](../tests/platform_update/default-versions.json)，对应 [2.2.8 发行记录](workbench-2.2.8-release.md)。

1. 在 [Workbench SDK artifact](../.github/workflows/sdk-artifact.yml) 里单选 `single-extension`。默认用已发布角色，也可以用 `manager-commit`、`desktop-commit` 指定要替换的源码提交。两种情况都核对重启预告、过期确认和实际桌面菜单。
2. 核对[单包脚本](../tools/test-single-extension.ps1)的 23 个工作进程。单包与语言共 9 个，旧版 SDK 分两轮创建、迁移和回读共 6 个。再从宿主和桌面各用一份新档案运行 `suite-install`、`suite-disable`、`suite-remove` 和 `suite-empty`。日志应有 19 个 `SINGLE PASS` 与 4 个 `MIGRATION PASS`。检查 `single-extension-evidence` 中的 6 张 PNG。指定源码提交时另有相应的测试 XML。
3. 私有演练另起一次工作流。选择 `source-upgrade`、`released-role-sdk`，使用发行记录的三份角色提交和 `runtime-logs`、`workspace-extensions`、`desktop` 这些键提供 `plugin-commits`。关闭 `single-extension` 与 `runtime-stress`，留空 `ai-commits`。核对 `source-integration-evidence` 中的 SDK、各角色提交和摘要、4 份测试报告以及全新安装、备份和恢复回执。
4. 正式候选只采用重新下载的已发布角色包。重开时核对实际版本、配置、受保护文件及数据，不以安装动画进度推断。个人设备复核按[手验步骤](workbench-2.2.7-release.md#安装后手验)操作。
