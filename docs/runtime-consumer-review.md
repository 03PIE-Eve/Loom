# 插件消费者技术复核

本轮以 [2.2.8 正式包与维护边界](#228-正式包与维护边界)为准。[维护者已接受三个试点](#维护者复核结论)。独立开发者复现和最终签核见 [REV 清单](runtime-signoff.md#三项人员复核)。

早期复核使用 Loom `c2cb378` 的独立源码快照，按 [M0-03 与 M1-09 的验收条件](plugin-runtime-1.0.md#part-3)核对 [ADR-0011](adr/0011-sdk-composition.md)、调用仓、公开头文件和安装树测试。Session 只读源码，未运行 AI 集成。

## M0-03 三个试点

### 可选压缩 · Session 维护者

[激活入口](https://github.com/03PIE-Eve/Loom-AI-Session/blob/e67b08dca2ac7df9654493c18cdf8f6bd705d993/src/activation.cpp#L169-L179)将 Gateway 声明为强依赖，普通压缩和带计量的压缩各由一个子实例观察。[会话回归](https://github.com/03PIE-Eve/Loom-AI-Session/blob/e67b08dca2ac7df9654493c18cdf8f6bd705d993/tests/session_service.cpp#L207-L231)要求在直接回答期间撤回、补回、再撤回压缩时，会话引用仍可调用，请求编号不变，替代服务只获得一个租约。

用 [sdk.composition_observer](../tests/unit/composition.cpp) 的整数服务重放。先不发布，依次发布 1、撤回、发布 2、停止父实例，再发布 3。实测回调序列为 `1, 0, 2, 0`，其中 0 表示解绑。旧引用失效，父代不随可选服务换代，停止后没有 3。将可选依赖交给父代直接消费会扩大退役范围。

**恢复边界。** 实测 `sdk.composition_incompatible` 中不兼容服务换成兼容服务后，子实例仍为 Failed。首次附着抛错后执行撤销，再次重试才成功。Session 和编辑器示例只检查观察器创建是否成功，未保留可直接重试的子句柄。有就地恢复需求的调用方要保存该句柄，确认快照有效后检查 `snapshot().value().failure`，纠正后调用 `retry()` 并等待回执。普通缺席进入 Pending，可随服务到达自动恢复。

### 能力订阅 · Platform 维护者

[Directory::observe](https://github.com/03PIE-Eve/Loom-Platform/blob/a154c67f475339f32eedc9227fafd196c71c4780/src/capability.cpp#L30-L69)通过 `events_.on(owner, …)` 把回调交给订阅者。发布者清理另按注册修订核对路由。两个订阅者同时收到开始事件，在工作进行中停止甲，乙应继续收到完成事件。重挂甲后关闭旧令牌不得移除新甲，发布者的路由修订不应改变。保留现有 EventBus 即可，不能给同一监听器再登记一套撤销。

本次独立运行 [sdk.registration](../tests/unit/registration.cpp) 核对自定义服务的等价约束。甲换代时旧登记立即失效，异步撤销结束前两份租约仍在。甲停止后只剩乙的一份，关闭内核后登记表为空。另覆盖安装失败、提前关闭和安装中重入停止。此项验证 `registerOwned`，Platform 的真实订阅路径另见[归属与适配器](runtime-ownership.md#已有适配器)。

### 追踪容量 · Loader 负责人

[正式缓冲](https://github.com/03PIE-Eve/Loom-Platform/blob/a154c67f475339f32eedc9227fafd196c71c4780/src/observability.cpp#L10-L46)容量固定为 512，每次激活创建缓冲，目录订阅由子实例持有。目录重连只替换订阅。配置试点使用受控消费者，未给产品增加设置，也未经过工作区保存路径。

1. 用 `testing::Fixture` 注册一个输出历史服务的 Runtime。每次激活按 `ctx.config()` 指定的容量创建空队列，满时移除最早记录。以 `"512"` 挂载，写入 1–12，保存实例快照与旧服务引用。
2. 调用 `instance.update("4", first.revision)`，排空队列，核对 `target` 返回 Active。实测实例编号不变，代次 1 → 2，旧引用失效，新服务历史为空。该结果重现了普通更新会丢失本代内存状态的问题。
3. 写入 13–18，使用第一次的修订请求容量 8。实测返回 `ConfigConflict`，代次和修订不变，仍保留 15–18。`finish()` 成功。

[M2-06 的独立试点](runtime-configuration.md)另行验证。兼容的原位更新在 512 → 4 → 8 后两次均保留 9–12，拒绝 0、513 和非整数后仍保持记录和运行修订。普通更新的结果不能计入这项验收。

跨域和拒投分别用 [sdk.composition_contracts](../tests/unit/composition.cpp) 与 [sdk.fixture](../tests/sdk/fixture/main.cpp) 复核。外域同名服务的租约始终为零。调度器拒投后返回 `SchedulerClosed`，用户回调未执行。仍有租约和未完成的清理时，夹具报告阻塞资源，解除后才能正常结束。

## M1-09 独立消费复验

### 安装包与工具链

| 输入 | 复核结果 |
| --- | --- |
| [50110469153](https://github.com/03PIE-Eve/Loom/actions/runs/50110469153) 的 Workbench SDK 2.1.0，Loom `de5f66a` | ZIP SHA-256 为 `3f49475770cd250a0ae4ceb20ab0f3e8215ff6abed2f114dbc6e7386253648c1`。包内 69 个 `include/plugin_runtime` 头文件及 Testing 的夹具头均与 `c2cb378` 逐字节相同。编辑器示例仍是旧版。 |
| [50111923590](https://github.com/03PIE-Eve/Loom/actions/runs/50111923590) 的 `sdk-checks.xml` | 34/34，含 `sdk.installed_core_consumer`，MSVC 19.44.35222.0。 |
| [50112636513](https://github.com/03PIE-Eve/Loom/actions/runs/50112636513) 的 `core-standalone.xml` | 搬迁安装树后 1/1，MSVC 19.44.35230.0。原始 XML 的 SHA-256 为 `16c29a015f3157cb3fbff624b22129b1e381a4078f9723627a121198053203d3`，与同批 JSON 相符。 |

两个 Windows 作业的工具集目录都叫 `14.44.35207`，编译器完整版本不同。旧 ZIP 的 CMake 包要求 19.44.35222.0，不能据另一次安装树通过就推断该 ZIP 与 19.44.35230.0 兼容。旧 ZIP 在 Linux 配置时按预期拒绝非 Windows/MSVC/x64 工具链。

### 仓库外对照

单独用 `core-gcc-release` 预设和 GCC 14.2 构建 `plugin_runtime_core` 静态库。将其复制到含空格的新目录，另放未改动的消费者源码和旧 ZIP 解出的头文件。以空环境启动编译器，只设置 PATH、HOME、TMPDIR 和 LC_ALL。在空工作目录运行程序。依赖清单不含平台源码和构建目录，动态依赖不含 Qt。此项只验证 Linux 源码消费，未执行 Windows DLL。

在独立目录内，`prefix` 指向解压树，`consumer.cpp` 每次替换为对应样例。可用下列命令复测。

```bash
g++ -std=c++17 -O1 -DNDEBUG -Wall -Wextra -Wpedantic -Werror \
  -I "$PWD/prefix/include" -I "$PWD/prefix/include/PluginRuntimeTesting" \
  -MMD -MF consumer.d consumer.cpp libplugin_runtime_core.a -pthread -o consumer
./consumer
```

- ZIP 自带的编辑器输出 `off/on/off`。[当前编辑器](../examples/runtime/composition_demo.cpp)输出 `Editor epoch 1: exporter off/on/off/on, draft preserved`，保存回执结算前停止任务仍未完成。
- [独立夹具](../tests/sdk/fixture/main.cpp)两次得到 `Pending → Failed → Active → Pending → Active → Disposed`。上述新版编辑器与夹具输出也与 50112636513 的 GCC `core.xml` 一致。
- 另运行组合测试的 observer、incompatible、forward、reverse、contracts、declarations，注册测试和受控缓冲。连同两个版本的编辑器及夹具，共 11 次进程执行均正常退出。
- 去掉 Testing 包含目录后，编译在夹具头失败。另用强制包含的包装头逐次模拟单个 API 改名，不修改 SDK。编辑器在 `definePlugin`、`observeService` 两处分别编译失败，夹具在 `registerOwned`、`ScopedTimer::interval` 两处分别编译失败。四项为本地负例。

### 教程验收进展

- **A**　[安装树脚本](../tests/sdk/installed_core_consumer.cmake)将夹具与安装包中的编辑器、追踪示例分别配置、构建和执行。50112636513 的 Windows 通过日志截断于编译阶段，基线只记录了 cmake.exe 的可执行文件摘要。独立开发者仍需用含新版示例的同一构建按[指南](sdk-consumer.md#先运行不依赖-qt-的组合示例)复现，保留构建提交、包或安装树摘要、编译器完整版本、Core DLL 摘要、程序输出和退出码。
- **B**　M1 的安装检查覆盖组合示例和夹具。M2-06 已增加[原位配置教程](sdk-consumer.md#只调整追踪容量)，在独立安装树中复验拒绝更新时原有记录和修订均保持不变。详见[本轮复验](runtime-progress.md#配置复验)。

## M2 候选安装文件对照

[工作台 SDK 运行 50124961069](https://github.com/03PIE-Eve/Loom/actions/runs/50124961069) 对应 `0e4fcd6`。包内 include 目录的 71 个 C++ 头文件（含独立测试目标）、宿主私有的 diagnostics.hpp 和 composition_demo.cpp 与对应提交逐字节一致。示例运行到第二次服务恢复，保持草稿。

另外在仅含该 ZIP 的头文件和同提交 Linux Release 静态 Core 的临时目录中，以 GCC 14.2 严格编译并执行编辑器、独立夹具、生命周期观察、依赖诊断四个入口，4/4 通过。检查编译依赖清单没有 Loom 源码路径。只跨平台复用源码和头文件。Windows DLL 的装载由 Windows 工作流验证，未计为独立开发者签核。

## 原位配置教程复验

M1-09 B 与 M2-06 使用同一份[编辑器和追踪示例](../examples/runtime/)。源码检查使用 `40b97a9`，工作台 SDK 作业使用只更正离线链接的 `5b91272`。两个 Windows 作业均在搬迁后的 SDK 安装树关闭 Qt 查找，实际编译并运行夹具、编辑器和追踪示例。保留两个工具链各自的结果，避免混用二进制文件。

| Windows Release 来源 | 编译器 | plugin_runtime_core.dll SHA-256 |
| --- | --- | --- |
| [源码独立安装树](https://github.com/03PIE-Eve/Loom/actions/runs/50137481346) | MSVC 19.44.35230.0 | `1809acde2895554862b67cb0f94ebcac86bbb15decaea67ecf22310fef8196e4` |
| [工作台 SDK ZIP](https://github.com/03PIE-Eve/Loom/actions/runs/50141947937) | MSVC 19.44.35222.0 | `da1b1cbc0e3a6a7e5036b60e69a520717128c354a9bd1943187d28d958d61ace` |

ZIP 中的 72 个公开 C++ 头、宿主 diagnostics.hpp、两个示例源文件、trace_buffer.hpp 和生成 Qt 元数据的 QtPluginContract.cmake 均与同提交源码一致。另在临时目录用 ZIP 中的头和同提交 Linux GCC Debug 静态 Core 编译，依赖清单未引用源码目录。编辑器、追踪示例、测试夹具、原位提交、生命周期观察、依赖诊断 6 个入口均成功退出。追踪输出为 `Trace epoch 1: 512 -> 4 -> 8, retained 9..12, listener closed`。

对同一目录的追踪示例分别用强制包含的包装头模拟 `Context::bindConfig`、`Instance::updateInPlace`、`Context::runningConfig`、`ConfigCell::read` 改名。四次均以相应成员缺失编译失败，示例和原头文件保持不变。以上为自动检查，M1-09 A 仍需未参与实现的开发者按教程独立复现。

## M3 并行复核

### M0-03 试点复核清单

| 评审方 | 新增证据 | 待确认的调用方约束 |
| --- | --- | --- |
| Session 维护者 | `core.fault_gates` 序列 0 将错误域服务、只到一项输入、父停止及正确输入晚到放在同一条序列 | 停止后不再附着，输入缺失期间可选功能不改变主业务身份。未启动 LLM 联装。 |
| Platform 维护者 | [授权与生命周期](https://github.com/03PIE-Eve/Loom-Platform/blob/a154c67f475339f32eedc9227fafd196c71c4780/tests/services.cpp#L166-L267)与调用者换代、重挂各 100 轮 | 权限服务和服务修订都不变时，旧授权也必须随调用者代次失效。 |
| Loader 负责人 | [保存中断](../tests/qt/config_store.cpp)用真实文件及已持久化的草稿检查 3 个窗口各 100 次 | 先检查磁盘基线，保留外部编辑，明确采用或重定基后才保存。 |

这批自动复验只记录行为与反例。后续维护者判断及适用版本见[本轮结论](#维护者复核结论)。

### M1-09 独立收银台

本轮以 M2 工作台 SDK 包（SHA-256 `1e673be60ed2478e7bc352d2db12d894eb67d2eeb5b5f754affee3c9154cecb1`）中的[组合教程](sdk-consumer.md#先运行不依赖-qt-的组合示例)编写收银台探针。独立目录只依赖 22 个安装树公开头，链接匹配的 Linux Release 静态 Core，清空运行环境后结果相同。Windows SDK 的 CMake 包按预期拒绝 Linux 工具链。

价目表到达后金额为 100。优惠服务首次缺席时没有回调，能力不符时子实例报告 `service.capability`。更正后需显式重试，当前操作的 `target` 已为 Active，`ready()` 仍保留首次失败。优惠发布、撤回和重发后金额依次为 85、100、92，父实例代次仍为 1。强依赖价目表撤回再恢复后旧引用失效，父实例进入第 2 代，金额 192。最后收到无错误静止回执。

指南已补充原生命令退出码、产物检查及首次失败与当前回执的区别。探针验证了公开接口，仍需未参与实现的开发者在干净的 Windows 安装树按教程复现，记录工具链、包摘要、首次构建、依赖变化及退出结果，方可勾选 A。

再用 [M3 的 Windows SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50191139871) 复跑。核对包摘要见[实施记录](runtime-progress.md#m3-复验)。与上述 M2 包相比，75 个公开头逐文件相同，安装包所带指南与本轮源码一致。重新编译同一收银台，空目录运行输出逐字节相同，动态依赖中无 Qt。独立 Windows 工程仍由源码工作流运行，Linux 探针没有加载 Windows DLL。

## 合并后的消费者复验

[主线 e4106625](runtime-progress.md#合并-131-后的回归)保留工作台契约 9。使用正式 Workbench SDK 2.2.0 的头、主线 GCC 14.2 Debug 静态 Core、Platform 0.2.0（`885ae4c4`）、Platform Contracts 1.2.0（`65e25a36`）和 SQLite 3.51.1。以下结果属于可复跑的技术检查。

| 检查 | 复验结果 |
| --- | --- |
| M0-03 平台授权 | 搬迁后契约 1/1、平台 7/7。仅改变调用者代次 100 轮，权限服务、业务服务与路由修订保持不变。100 次旧授权均在执行前被拒，100 次新授权各执行一次。 |
| M0-03 两个能力观察者 | 每轮在开始事件后关闭甲，乙继续接收完成事件。重挂甲并再次关闭旧令牌，100 轮、200 次调用中甲收到 300 个阶段事件、乙收到 400 个。扩至 257 次调用后，514 个阶段中精确保留最后 512 条，关闭时零绑定。 |
| M0-03 Loader | 追踪、保存、回退、依赖失效、恢复各用 100 个独立进程，500/500 通过。仅覆盖受控配置场景。 |
| M1-09 外部消费 | 在含空格的独立路径清空继承环境，C++17 严格警告构建 6/6。收银台探针、随包的组合及配置示例、夹具、主线就绪及调用策略示例各运行两次，输出一致。依赖清单未引用主仓或 Qt。去掉测试头后按预期编译失败。 |

Linux 验证只用正式包的公开头、测试头和随包示例。新增示例来自主线。该批未执行 Session 模型流程、维护者评审和独立开发者复现。

## 契约 9 试点复验

2026-12-18，按[合并 #132 的主线](runtime-progress.md#合并-132-后的回归)复核三个试点。以下为源码检查和自动化对照。Session 与 Platform 探针使用正式 SDK 的头文件和主线 GCC Debug 静态 Core。Loader 使用 Qt 5.15.2 和临时工作区。

| 试点与评审责任 | 复现方法 | 观察与判断 |
| --- | --- | --- |
| [Session 0.14.0](https://github.com/03PIE-Eve/Loom-AI-Session/blob/a6e3bb37d6a3ceec74f516366f4b4e3b772ff9fa/src/activation.cpp#L169-L180) 维护者 | 核对 22 处可选绑定。用两个整数服务代表两种压缩能力，挂起主调用后撤回增强，对照子实例观察和发布者直接消费。 | 100 次进程输出一致。子实例观察时主输出仍可用，发布者保持第 1 代，主调用只完成一次。直接消费时原输出失效，发布者收到取消并进入第 2 代。保留子实例观察。错型纠正后仍须显式重试或重建，是否保留单项重试句柄待评审。未运行 Session 或模型。 |
| [Platform 0.2.0](https://github.com/03PIE-Eve/Loom-Platform/blob/885ae4c4195261e387749bf367d565821c1b9438/src/capability.cpp#L30-L69) 维护者 | 调用开始后停用订阅者甲，保留乙。重挂甲后关闭旧令牌。另固定权限服务和路由，让调用者换代 100 轮。 | 5 个场景通过。两次调用中甲获 3 个事件，乙获 4 个。旧授权、迟到批准和重放各拒绝 100 次，新授权各执行一次。故意绑错所有者会向已退出的甲投递。另在移除授权清理的对照中，第 1,025 次签发失败。保留订阅者、发布者和调用者各自的清理职责。 |
| [Loader](runtime-configuration.md#确认磁盘冲突) 负责人 | 用受控追踪样例从会话目标追到运行实例。先普通更新，再在独立会话原位调整，分别检查旧引用、记录和真实磁盘。 | 普通更新换代且清空历史。原位调整 512 → 4 → 8 保持第 1 代及记录 9–12。原有 12 项通过，排队、已提交未回执、已冲突未回执各复跑 100 轮。目标修订相同时仍可能换一份外部冲突，确认前应复核所展示的快照。 |

## 正式 SDK 外部工程复验

[Windows 作业 50278587184](https://github.com/03PIE-Eve/Loom/actions/runs/50278587184) 只检出[外部工程及脚本](https://github.com/03PIE-Eve/Loom/tree/ee5e3d2313ef424203dadc34c8ee28273fa60b6a389dbb8285be1507ff7b6c5e/tests/sdk/standalone-review)与编译器安装脚本。验证分支与平台源码分开。输入为[正式 Workbench SDK 2.2.0](runtime-release-review.md#正式-sdk-制品)，发行提交 `5c829146`，ZIP SHA-256 为 `59c174a202c4ec1e306b1c67969e3ac45f1f540639e7dd9b87a7a75d7e7bb57a`。

在 MSVC x64 19.44.35222.0 开发终端，将外部工程的三个文件与 ZIP 放到空目录，用 x64 PowerShell 7.2 以上（本次为 7.6.11）、CMake 3.31.6 和 Ninja 1.13.2 复跑。结果目录使用新路径或空目录。

```powershell
$sdk = (Resolve-Path .\Workbench-SDK-2.2.0-windows-x64.zip).Path
$out = Join-Path $PWD ("receipt " + [guid]::NewGuid())
pwsh -NoProfile -File .\accept.ps1 -SdkZip $sdk -Evidence $out
if ($LASTEXITCODE -ne 0) { throw 'SDK consumer failed' }
Get-Content "$out/result.json"
```

首次 Release 构建成功。编辑器示例保留草稿，追踪示例保留记录 9–12。外部程序确认实际装载程序旁的 Core DLL，SHA-256 为 `1ed46fb9eadc1b244af827386706f22005d3cd730e79878f71a867534d9604fa`。仅有错误主版本时保持 Pending。正确依赖到达后读到 32°F，撤回时输出消失，恢复后同一实例从第 1 代进入第 2 代，读到 68°F。旧引用两次均被拒绝。退出时静止、零错误，夹具关闭成功。

`consumer-evidence` 中的 `run.log` 和 `result.json` 记录 11 步。前 10 步退出 0，最后故意改用静态 CRT，CMake 退出 1 并明确要求 `MultiThreadedDLL`。本轮覆盖进程内挂载和共享 Core 装载。M1-09 A 所需的独立开发者本人复现仍未执行。

## 2.2.8 正式包与维护边界

2026-12-21 至 22 日，Windows x64，MSVC 19.44.35222.0，工具集 14.44.35207。工作台契约 9。核对 [Session 0.14.0](https://github.com/03PIE-Eve/Loom-AI-Session/tree/a6e3bb37d6a3ceec74f516366f4b4e3b772ff9fa)、[Platform 主线](https://github.com/03PIE-Eve/Loom-Platform/tree/4a04b19cf6fe32e787e091beecb289c01a553373)和 [Loader](runtime-configuration.md)。宿主回归通过 14/14，含 1 项登记、6 项组合与 7 项 Loader。原始 `rev-verify.xml` 的 SHA-256 为 `dac8e51129cfab3f21dc0a673a05ed71c0f0dbfce2e3ce06bd076710f7526588`。

### 维护者复核结论

2026-12-23，`03pie` 代表 Session、Platform 和 Loader 三项维护职责，复核上述 2.2.8 批次、[最小复现与反例](#契约-9-试点复验)后逐项接受以下边界。M0-03 A（REV-01）通过。三项判断由同一人作出，范围仅限本批试点。REV-02 和 REV-03 仍待各自的独立记录。

| 维护职责 | 复核依据 | 接受的行为及限制 |
| --- | --- | --- |
| Session | 结合[可选绑定](ai9-2.2.8-results.md#可选绑定)和 `sdk.composition_incompatible`。普通缺席恢复后只绑定一次，类型错误已失败时仅替换服务无法恢复 | 子实例观察两种压缩能力，撤回不取消主问答。纠正错型后显式重试或重建。如需单项重试，调用方须保留子实例句柄 |
| Platform | [能力桥业务回执](ai9-2.2.8-results.md)与[换代验证](plugin-update-plan.md#同一镜像重建)。调用方、订阅者和发布者各自撤回，检查重放、旧授权及迟到响应 | 由订阅者持有监听，发布者按修订撤路由，调用者退出撤授权。拒绝旧授权、迟到批准和重放。旧令牌不得影响新登记 |
| Loader | `p3.loader_*` 核对加载、结构和动作。另用正式示例验证 512 → 4 → 8 保留 9–12。磁盘冲突以[配置专项](runtime-configuration.md#确认磁盘冲突)的外部修改反例为准 | 默认更新换代，双方均声明支持时才能原位调整。确认覆盖前重新核对展示过的磁盘快照 |

后续变更可选服务的失败恢复、订阅所有权、授权时效或配置更新方式时，按受影响的职责重跑对应反例。Loader 的追踪容量使用受控样例，实际产品的配置策略仍按[原位更新约定](adr/0013-in-place-configuration.md)执行。

### 外部复现材料

从[公开外部工程](https://github.com/03PIE-Eve/Loom/tree/ee5e3d2313ef424203dadc34c8ee28273fa60b6a389dbb8285be1507ff7b6c5e/tests/sdk/standalone-review)取三个文件。按本批版本与摘要更新验收脚本，使用上方同一复现命令，将输入文件替换为[正式 2.2.8 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.8)。不依赖 Qt。两个示例和外部应用均从独立目录生成，记录各自实际加载的 Core。另将材料打包，展开到含空格的新目录，移除进程内原有 SDK、Qt 和仓库查找路径后重复一遍。

| 输入或回执 | SHA-256 |
| --- | --- |
| `Workbench-SDK-2.2.8-windows-x64.zip` | `00c5b8ee5ade81ae495ad42e70cf98dfb32547324bab1571eed00e6eb542d9fe` |
| `accept.ps1` | `f9aa9b5351549c93c88b307b1ea77dc309bb094e48cc2f0bafdaf7e38b2e5ebe` |
| `plugin_runtime_core.dll` | `67ff38020917589e36a68803696f4738a26e59a1defec6986fb95ae726da889e` |
| 首次 `result.json` | `3067d53156024dc635131777a04e80861cd8ece63adeb88e343e7be04816129c` |
| 复验包 `Loom-REV-02-SDK-2.2.8.zip` | `31e3a7f835a47ac7fa59b5427148968f52ae5ac3a5a884fbfd2c3fe868ee4fea` |
| 解压重跑 `result.json` | `b241da5ff64474bda9bcc66b3ccc06834ef882d9c7e1f4506649d9b9e024acfc` |

两次 11 步结果一致。导出器撤回和恢复保留草稿。错误主版本时等待，正确依赖到达后第 1 代读到 32°F。撤回后再次等待，恢复后同一实例第 2 代读到 68°F。旧引用在等待和恢复后均被拒绝，退出静止、零错误。最后一项静态 CRT 配置按预期退出 1，其余十项均为 0。复验包附空白回执，保留独立开发者本人填写的首轮命令、工具版本、失败与修正、结论和日期。

## 2.2.9 外部复现材料

本批继续使用[公开工程](https://github.com/03PIE-Eve/Loom/tree/ee5e3d2313ef424203dadc34c8ee28273fa60b6a389dbb8285be1507ff7b6c5e/tests/sdk/standalone-review)。`CMakeLists.txt` 与 `dependency.cpp` 沿用[上次复验](#外部复现材料)，`accept.ps1` 只更新 SDK 版本及 ZIP 摘要。按[消费指南](sdk-consumer.md#先运行不依赖-qt-的组合示例)准备 MSVC x64 开发环境，将[正式 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.9)与 `review` 目录放在一起。运行前先检查脚本并核对下表摘要。保留首次结果，复跑使用新目录。

```powershell
$out = Join-Path $PWD ("evidence-" + [guid]::NewGuid().ToString('N'))
pwsh -NoProfile -File .\review\accept.ps1 -SdkZip .\Workbench-SDK-2.2.9-windows-x64.zip -Evidence $out
```

| 输入或回执 | SHA-256 |
| --- | --- |
| `Workbench-SDK-2.2.9-windows-x64.zip` | `e6710d2489b3aa57c523342195f720251e15d08c99993898368847f607126ac5` |
| `accept.ps1` | `7069528d70f1cbc65c56772d0e96cf60fca68d239e6b4a24232aaa501d720fc4` |
| `plugin_runtime_core.dll` | `e3b9c44832ce2bbb25fe4b63f8bf7e29a831b4eb2e89a909763a9100463b9cbb` |
| 本机复验包 `Loom-REV-02-SDK-2.2.9.zip` | `c40331b870ad8a013645462ac3a7be4d1b58de10e6acc127e1b2d08044f1e8c4` |
| 首轮 `result.json` | `81b8e8554141c06dbff7d7e21c1980dc2aa2a155aa96c3255f0e115b08571ad7` |
| 解压重跑 `result.json` | `90087c10e693f91ce60a026bfa6a07eb3e76cd619f053068d259e58b6b981fdf` |

两个独立目录各执行 11 步。前十项退出 0，末项按预期拒绝静态 CRT。两个示例和外部工程使用同一份 Core。撤回与恢复保留草稿，失效输出被拒绝，退出错误为零。另复跑就绪与调用策略示例，分别验证重复通知不派发任务和七种无效选项均在激活前被拒绝。两次技术检查由同一环境完成。[REV-02](runtime-signoff.md#三项人员复核) 仍须未参与实现的开发者独立复现，记录本人首轮操作和结论。

## 2.2.9 交接复验

2026-12-26 用[同一批公开输入](#229-外部复现材料)重新组包。交接包附逐文件摘要、环境要求、复现命令和首轮记录模板。Windows x64、MSVC 19.44.35222.0、CMake 3.29.7、Ninja 1.12.1。先运行原工程，再从新包解压至独立目录运行。两次各 11 步均符合预期，示例和消费者的 Core DLL 与正式 SDK 一致，依赖恢复后旧输出仍被拒绝，静态 CRT 反例按预期失败。

**复现时请核对 SDK 版本。** 2.2.9 归档中的 `share/PluginRuntime/docs/sdk-consumer.md` 仍有 2.2.8 下载链接。[主线指南](sdk-consumer.md)随新版更新。复现本批次请使用 [Workbench SDK 2.2.9](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.9)，归档 SHA-256 为 `e6710d2489b3aa57c523342195f720251e15d08c99993898368847f607126ac5`。交接包保留原始归档。

| 本机证据 | SHA-256 |
| --- | --- |
| `Loom-REV-02-SDK-2.2.9-local.zip` | `aaabcc33c954af31623ec55ec904ead2a067075f51c5a19d2338606d6ecd3655` |
| 原工程 `result.json` | `96b46850ff22915ac04de4a636606b652a79a66dad18748a6824a9a449135f45` |
| 从交接包解压重跑的 `result.json` | `dd8594135777167dae393eb1c041105876ec7f5737e09d66ba7755d112f9f334` |

另用错误摘要验证脚本在解压前停止，未执行构建步骤。再次指定同一非空证据目录会被拒绝，首轮日志及结果摘要不变。

两次运行共用同一台开发机。REV-02 保持待验。未参与实现的开发者仍需提供首轮操作、工具版本、退出状态、遇到的问题、每次更正及本人结论。

## 2.2.10 外部复现材料

2026-12-26，使用[同一外部工程](https://github.com/03PIE-Eve/Loom/tree/ee5e3d2313ef424203dadc34c8ee28273fa60b6a389dbb8285be1507ff7b6c5e/tests/sdk/standalone-review)和[正式 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.10)。交接包内保留 SDK 原始 ZIP、示例、脚本、逐文件摘要与空白回执。相对[上一批](#229-外部复现材料)，外部工程只更新 `accept.ps1` 中的 SDK 版本和摘要。开发包中的[消费指南](sdk-consumer.md#先运行不依赖-qt-的组合示例)已指向 2.2.10。

仅使用公开下载时，按上方链接取 `CMakeLists.txt`、`dependency.cpp` 和 `accept.ps1`，保存到 `review` 子目录。脚本中的版本说明从 `2.2.0` 更新为 `2.2.10`，将 `$record.sha256.zip` 比较的原始摘要替换成下表 SDK 的摘要。按 UTF-8 无 BOM、LF 换行保存，核对三个文件的摘要后再运行。

在 Windows x64 的 VS 2022 开发终端中使用工具集 14.44.35207、编译器 19.44.35222.0、动态 CRT、PowerShell 7、CMake 与 Ninja。先核对文件和脚本，再从交接包解压目录执行。复跑使用新的证据目录。

```powershell
$out = Join-Path $PWD ("evidence-" + [guid]::NewGuid().ToString('N'))
pwsh -NoProfile -File .\review\accept.ps1 -SdkZip .\Workbench-SDK-2.2.10-windows-x64.zip -Evidence $out
```

| 证据 | SHA-256 |
| --- | --- |
| `Workbench-SDK-2.2.10-windows-x64.zip` | `fbdb08df47fb11d9cbb581f83d4351af21eff8e1a0637b4b4e0c1c1edb1fde4a` |
| `accept.ps1` | `22493cbadbe74cd8a1e3e5e8ae9ac41ff976950525bf5c0c99e19caf10ca0248` |
| `CMakeLists.txt` | `babf97805e463b7ff975c9fb5d556572674120ee5a47157a5b2dcabb0b8c2133` |
| `dependency.cpp` | `4cd2093733049fa52872dac70e960b3a4f76f9dae817cb3d6b1dbfa0dbf1515a` |
| SDK 的 `plugin_runtime_core.dll` | `06b35868a5ace5dcbdca8f130298cb720ac3c7461f7c82250194e79162866c96` |
| 本机交接包 `Loom-REV-02-SDK-2.2.10.zip` | `f50824c58afbd6e0493c222dda926cd19b367d76fd318bf596c4b3ab54c4c4a4` |
| 原工程 `result.json` | `c8f6b069b89ed72d8d716374aa31c5f53bcf79a2595718a6c01152190f5e678e` |
| 解压重跑 `result.json` | `4d82941fa281657514eae307526e4abfbd1a37a3b01cae6fa5769d3fe5f8f8e0` |

两份干净目录各完成 11 步，前十项退出 0，最后一步按预期拒绝静态 CRT。两次均保留编辑草稿，依赖恢复后继续拒绝旧输出，退出错误为零。另测错误 SDK 版本与已占用证据目录，均拒绝且保留已有记录。

本机两次使用同一开发环境。**REV-02 待验。** 未参与实现的开发者须保存首轮操作、工具版本、退出状态、遇到的问题、修正及本人结论，无需提供凭据或个人路径。

## 2.2.12 外部复现材料

2026-12-31，已按 [Workbench SDK 2.2.12](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12) 重新准备 REV-02 交接包。包含官方 ZIP、外部工程、验收脚本、逐文件摘要和空白回执。工作台安装器仍为 2.2.11。独立复现无需安装桌面、Qt 或模型。

[外部工程](https://github.com/03PIE-Eve/Loom/tree/ee5e3d2313ef424203dadc34c8ee28273fa60b6a389dbb8285be1507ff7b6c5e/tests/sdk/standalone-review)的 `CMakeLists.txt` 和 `dependency.cpp` 沿用[上批摘要](#2210-外部复现材料)。脚本只替换版本说明和预期 SDK 摘要。使用交接包时无需编辑。核对 `SHA256SUMS` 后，在 Windows x64 开发终端从包根目录执行。

```powershell
$out = Join-Path $PWD ("evidence-" + [guid]::NewGuid().ToString('N'))
pwsh -NoProfile -File .\review\accept.ps1 -SdkZip .\Workbench-SDK-2.2.12-windows-x64.zip -Evidence $out
$exitCode = $LASTEXITCODE
Get-Content -LiteralPath "$out/result.json"
"exit=$exitCode"
```

| 文件 | SHA-256 |
| --- | --- |
| 原始 SDK ZIP | `1fc43394852c21fe02d0aa7692635e6923bfc08014f6c93b4c8a6d7733a536e0` |
| SDK 中的 `plugin_runtime_core.dll` | `4353f3ff924405b12050c4cdbf329ea6c8a19e1883b3addd880ebbec4b32c141` |
| `review/accept.ps1` | `2b6df24308e2443964e89ede4659e2ae7449207bc19993017d0fe3d6b175fea4` |
| 本机交接包 `Loom-REV-02-SDK-2.2.12.zip` | `46ac18071a5c7592fb656c0976ad52474f86fae945e2cb50f531eab1e5b333d2` |
| 第一个解压目录的 `result.json` | `68ad8a63c0a6e65394ece6f9ebc3c9d94a82f52539403eb452d8a0cd8e08a09c` |
| 第二个解压目录的 `result.json` | `89a73bd06035972c18562cdd081d107a0c07e5cc9b19ccd3d69a0affac97229d` |

本机使用 MSVC 19.44.35222.0、工具集 14.44.35207、动态 CRT、CMake 3.30.5、Ninja 和 PowerShell 7。两个目录均完成 11 步，前十步成功，最后一步按预期拒绝静态 CRT。核对草稿保留、追踪范围、撤回与恢复、拒绝旧输出和正常退出。另传入 SDK 2.2.11，解压前即被拒绝。复用非空证据目录也被拒绝，首次记录未变。

**REV-02 已冻结，尚无独立回执。** 以上两轮来自同一台开发机。恢复后，未参与实现的开发者需使用干净环境，保留首轮命令、工具版本、退出码、问题与修正、复跑记录及本人判断。自动审查或本机复跑不替代该结论。
