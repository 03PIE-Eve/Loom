# Materials 空闲热更新试点

**2026-12-26 · Loom 2.2.9。** [Materials 0.6.0 → 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.1) 已通过直接读取和正式 Harness 联装的空闲换版。换版及恢复后重新取得工具说明、快照和审批。见[两代正式包换版记录](plugin-update-plan.md#229-两代正式包复验)。下文同号的 0.6.1 测试样本只属于早期试验，按包摘要区分。

2026-12-20 · [插件管理专项](plugin-management.md) · [现有包和重启对照](plugin-management-validation.md) · [路线图](roadmap.md)

## 在 Loom 2.2.8 上复验

[Windows 回归](https://github.com/03PIE-Eve/Loom/actions/runs/50709097730)使用 Materials 0.6.0 正式包、管理器 2.2.2 和两个隔离后继版本。直接订阅与 Harness 联装各跑首次迁移、热更新及失败恢复、重开，6/6 通过，13 个反例均被拒绝。已加载 0.5.0 时，确认安装前即提示首次升级需重开。[十一插件联装](idle-service-updates.md#十一插件同一工作区)还检验了其他插件更新时 Materials 的根实例和代次不变。

## 在 Loom 2.2.7 上复验

[Windows 验收](https://github.com/03PIE-Eve/Loom/actions/runs/50673453062) 使用 2.2.7 主线和正式预装包。管理器 2.2.2 在确认安装前即提示从已加载的 0.5.0 升级到 0.6.0 需要重开。使用 0.6.0 正式包和仅供测试的两个后续版本，分别验证直接读取和 Harness 订阅的同进程换版、等待空闲、取消、失败恢复和再次启动。六个阶段全部通过。[回执检查与复跑记录](workbench-2.2.7-release.md#热更新复验)

## 合并与交付

[宿主 #147](https://github.com/03PIE-Eve/Loom/pull/147) 先并入 [880d386](https://github.com/03PIE-Eve/Loom/commit/880d3861cb8ba9f922310778b1754395612d9af5f2967aab4c35182caaf4ac25)，随后 [插件 #7](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/7) 并入 [b5e7fc5](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/b5e7fc5980077a67c7d8f4bf5a6fcfb52a47b60b)。两次合并的文件树与各自通过验收的分支相同。两个功能 PR 之后，由 [Loom #148](https://github.com/03PIE-Eve/Loom/pull/148) 更新版本，[Materials #8](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/8) 固定宿主并准备正式包。安装器使用已发布的三个角色，Materials 单独分发。

### 正式版验收

[工作台 2.2.5](workbench-2.2.5-release.md) 和 [Materials 0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0) 已发布。先升级工作台。若 0.5.0 已在运行，装完 0.6.0 后请完全退出并重开工作台。管理器 2.2.0 可能到提交后才显示待重开。从 0.6.0 开始，后续兼容的独立更新才可在空闲时生效。

[Windows 主线记录](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50628893437) 固定 [Loom `ac8dfd47`](https://github.com/03PIE-Eve/Loom/commit/ac8dfd4738cbf77a93f6891c4bdae167f584cf8d4e9c9821359bce836ba45a74) 与 [Materials `6aa7c255`](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/6aa7c2557097416cd2c994c446f765d6aabdffe3)。两组各通过 `migrate`、`live`、`reopen`。仅 `live` 内的切换和失败恢复使用同一个进程。

| 消费者 | 三阶段 PID | 同一进程内的服务实例，按初始、换版、恢复排列 |
| --- | --- | --- |
| 直接读取 | 1516、7040、1720 | 4 → 6 → 10 |
| Harness 0.18.0 | 7728、5168、7312 | 4 → 20 → 24 |

Harness 的资料连接 `19` 和父实例 `13` 保持不变，订阅代次从 1 经 2 到 3。新代接手后旧引用与迟到审批均失效。0.6.2 激活失败时恢复 0.6.1 的 DLL，以新实例和新服务引用重新提供读取。重开后仍能重新授权并读取。资料所有者使用临时内存快照。

| 正式构建与测试输入 | SHA-256 |
| --- | --- |
| [0.6.0 正式包](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/download/v0.6.0/loom_ai_tool_materials.pluginpkg) | `b41b9ac03fadd9cb77ff1de7a1c1e4c53d54641358144a738ce4093d4ac65053` |
| 0.6.0 实载 DLL | `b86961d5c4c373549f1d7956e27da6e8627bbe258b0e987b03e801aecd3aa2a7` |
| 0.6.1 换版测试包 | `2eaa5ace34da95551aab789cf9bec9ba296ca52a2798224ca3b32c9a69b43025` |
| 0.6.2 激活失败测试包 | `cf94a779050abc77a1ec77a75975432e643f223738ae5cea5d8ec535a8d5432e` |
| `materials-evidence` 归档 | `c378f8fe279b9bba9f3cafdea40762f6640b6b942a7f01c6f38800ed442fa678` |
| `plugin-release-assets` 归档 | `f8835771ad5e8c9f1e3c4d4b2787294ed0aeb9a7205e5e71865272910d0978cc` |

用两个归档比对版本、进程、实际模块、连接、审批与恢复回执。12 组刻意改错的记录均被拒绝。只发布 0.6.0。0.6.1 和 0.6.2 限于本轮隔离测试。下文的旧提交、摘要、PID 和断言统计保留为试点历史。

## 目标与约束

验证用户在工作台内安装一项普通更新后，已经运行的资料工具能否在同一进程接管下一次调用。只处理 `org.loom.ai.tool.materials`。工作台契约保持 9，PluginRuntime SDK 1.0.0，Workbench SDK 2.2.0，AI Contracts 3.2.0。正式模型与长稳继续暂缓。使用临时数据和内存中的合成快照，不读写用户安装或会话。

工作台和管理器保留已有换版判定与回退职责。验证代码放在插件仓库。资料所有者和 Harness 继续控制授权，插件不迁移调用票据、内容或旧代服务句柄。只改声明不足以证明在线切换。安装目录、驻留模块、服务绑定和重开结果分别验收。

## 工作项与门槛

| 编号 | 实施 | 验收条件 |
| --- | --- | --- |
| MAT-01 包与服务 | 发布工厂声明资料端口。根实例直接发布，去掉间接发布子实例。使用公开 SDK 构建 0.6.0 候选 A 与隔离的 B | 两个普通包身份、来源、契约和状态策略兼容，版本递增，归档与 DLL 分别不同。没有测试工厂进入发行资产 |
| MAT-02 首次迁移 | 导入正式 0.5.0 后装 A，跨进程读回 | 原进程仍运行 0.5.0，明确待重开。重开仅有 A 在用。不能计为热更新 |
| MAT-03 同进程更新 | 走管理器预览、确认和宿主换版。核对拒绝旧审阅、等待空闲、取消和重新提交 | 持有调用时不强切，取消不破坏旧代。成功后 PID、内核和会话不变，当前代、DLL 摘要、归档、实例及实际返回值对应 B，无待重启 |
| MAT-04 消费者 | 真实 Harness 绑定测试资料所有者与 Materials。用授权前后读取验证消费者与服务代次 | 旧引用失效，旧代动作不能使用新工具。新审批能读回合成内容和正确引用，无重复分派 |
| MAT-05 回退 | 提交有效但激活失败的隔离候选。检查失败阶段、恢复范围、旧服务引用与工作区 | 失败候选没有成为对外可用版本。B 的有效实例和消费者恢复，读回结果正确，重开仍为 B，不遗留待生效项 |
| MAT-06 复验 | 固定源码、三个预装角色、正式插件和工具链版本。将构建、测试、运行证据与文档交叉核对 | 留存可复验命令、版本、失败记录、进程与摘要。区分模拟资料所有者和真实消费者。不得将试点包列为已发布版本 |

## 对照和修正

- [插件 #7](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/7) 的根实例直接发布端口。A 取自同轮 `plugin-release-assets`。失败夹具与 B 都是独立测试目标。0.5.0、Harness 0.18.0 和三个预装角色使用正式包。该轮没有发布包。0.6.1 和 0.6.2 仅用于测试。
- [原宿主对照](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50621561924)中，直接消费者在 PID 3108 完成 A → B、恢复和重开。装入正式 Harness 后，工作台把 15 个实例纳入替换，包含另一棵父树和不相关的动态子实例。没有完整的拥有者重建协议，宿主在预检中拒绝更新。该轮按失败留证。
- 按 [ADR 0014](adr/0014-idle-update-subscriptions.md) 只退役独立订阅者的激活。`host.subscription` 检查审阅重算、调用等待、取消、清理屏障、候选隔离、正常发布和故障恢复。有输出、已注册工厂、携带迁移状态、仅有可选提供、父树另有依赖、额外获得其他租约六种情形均保留原有完整重建规则。
- [首次 Windows 跑通](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50622176809)为 6/6。Harness 组影响范围降至 3 个实例，即资料服务、对照消费者及 Harness 的资料连接。PID 5900 内由实例 4 切换到 20，失败后恢复为实例 24。新进程 7868 仍运行 B。
- [首版内存检查](https://github.com/03PIE-Eve/Loom/actions/runs/50622043462)发现新增成员扩大普通实例及替换事务的故障保留量。改由审阅事务持有订阅退役回执，保留原有计量标准。定向检查中 60 项正常结算、4 项故障保留与基准逐项匹配。全量复核也通过，未更改阈值。

## 验收结果

2026-12-20，[试点分支 Windows x64 终验](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50623521480)通过两组各三个阶段。每组用独立临时档案运行 `migrate`、`live`、`reopen`。仅在 `live` 内判断同进程换版。两组均使用真实 Windows DLL 和工作台管理器。第二组增加正式 Harness 0.18.0。资料所有者由测试程序提供，使用内存快照，没有接入实际 Session 或调用模型。

| 项目 | 结论 | 验收记录 |
| --- | --- | --- |
| MAT-01 | 通过 | 普通包 A 的契约测试 1/1。归档仅含一份 DLL、两个清单和两份说明。解包摘要与两次真实加载均一致。A 和 B 均声明 `replaceWhenIdle`，不交接状态 |
| MAT-02 | 通过 | 两组首次安装 A 后仍在运行 0.5.0，`pending=1`。重开进入 A，`pending=0`。首次迁移不计入在线成功 |
| MAT-03 | 通过 | 直接组 PID 6844，Harness 组 PID 7636。A → B 同进程完成，两组影响范围分别为 2、3。修改过的审阅被拒绝。占用期间可取消并继续读取。审阅后新开始的调用也会让提交等待，释放后切换，旧审阅失效 |
| MAT-04 | 通过 | Harness 连接实例 19 和父实例 13 保持不变。初始、换版、恢复后三次激活代次为 1、2、3，依次绑定资料实例 4、20、24。旧引用和旧代动作失效，两次待批授权均撤销，迟到批准被拒绝。三次有效读取各核销一次 |
| MAT-05 | 通过 | 0.6.2 故障夹具在激活时拒绝服务。两组均收到 `ActivationFailed` 和关联恢复回执。B 的 DLL 和安装代次不变，恢复后实例与服务标识更新。新进程 3236、7632 均读回 B，无待生效项 |
| MAT-06 | 通过 | 已核对工作流归档、实际加载的文件、消费者调用、工作区与重开记录。两组未出现额外服务。下方保留版本、摘要与复验步骤 |

[宿主源码回归](https://github.com/03PIE-Eve/Loom/actions/runs/50623304011)通过 GCC 和 MSVC 各 512/512，[Windows 安装版 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50623303988)通过 72/72。Linux 内存检查 466 项退出时无报告，46 项故障保留与基准一致。本地 `host.subscription` 连续通过 20 次，Qt 5.15.2 插件契约与换版对照 2/2，安装与发布辅助测试 7/7。

## 版本和复验

- **试点分支**固定 [Loom 06bdaaf](https://github.com/03PIE-Eve/Loom/commit/06bdaafa13a2c659b44c9152df6d13ce6aabb823f1f40782e231cf2e708a86d7) 与 [Materials 224d8f2](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/224d8f2fa37bea0d5770a2928df0445731d64e1c)。`build.json` 的 `4cc858b` 是 PR 工作流生成的临时合并提交，文件树与插件分支一致。
- Windows Server 2022，MSVC 14.44.35207，Qt 5.15.2。预装角色为 Ela 2.2.7、Run Logs 2.2.0 和 Workspace Extensions 2.2.0。版本与包摘要见 `roles.json`。
- 下面的 SHA-256 仅对应本轮产物。重建时按同一轮清单、运行文件和恢复回执核对，不能混用不同轮次的文件。

| 文件 | SHA-256 |
| --- | --- |
| A · 0.6.0 插件归档 | `83c8d430e90a9accc7f674a9af8e8ceda67eb905da05aa1b6fda92b33056b737` |
| A · 0.6.0 实际 DLL | `29b220976c0332dbe915c7f4b0924f8bd261f18344ddd6fda4337b90f9b06f48` |
| B · 0.6.1 插件归档 | `3353069d76531d93b01091498263dbdb1442997f356e24d8238af08f8f09cc98` |
| B · 0.6.1 实际 DLL，含恢复与重开 | `5cad197b2aca96c802cfc962846eee1967f289666a0a23fe155a82485cd45c7e` |
| `materials-evidence` 工作流 ZIP | `2c7c6be33198e41290b5d6988de27efa5141da75fca24056cde05b7182313819` |

1. 使用 [Core 构建和测试预设](testing.md)，运行 `ctest --preset core-gcc-debug -R '^host\.subscription$' --repeat until-fail:20 --no-tests=error`。
2. 在插件主线运行 `gh workflow run release-artifacts.yml --repo 03PIE-Eve/Loom-AI-Tool-Materials --ref main`。也可按[固定提交的本地复验步骤](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/blob/224d8f2fa37bea0d5770a2928df0445731d64e1c/docs/design.md)运行。无需发布插件。
3. 取同一轮 `materials-evidence` 和 `plugin-release-assets`，比对 `build.json`、`roles.json`、`plugin-release.json` 及解包后的 `module.json`。在 `results.txt` 按组检查六条 `MAT PASS`，核对 `pid`、`dll`、`connection`、`previousRetired`、`staleApprovalRejected`、`recovered` 与重开结果。

## 使用边界

验收结论限于上述宿主和插件组合。0.5.0 声明为 `restartOnly`。首次迁移按旧代规则重开。管理器 2.2.0 的首次升级预览没有预告重开，提交后会显示待生效。[管理器 #10 的预告修正](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/10)另行跟踪。只有两代均符合条件且宿主能安全处理依赖时，才可以在同一进程更换 DLL。旧 DLL 可继续映射，当前代和可调用的服务必须唯一。试点不授权其他插件或整组热更新。
