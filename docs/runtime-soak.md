# 同一工作台进程的长稳采集与复核

[PluginRuntime 1.0 M3-07](plugin-runtime-1.0.md#part-12) 要求同一批候选、同一 Windows x64 进程预热 1 小时，再连续计量 24 小时。[2.2.10 预检与演练](runtime-soak-plan.md#2210-实机记录)、[2.2.9 实机复测](runtime-soak-plan.md#229-实机记录)与 [2.2.8 采集和诊断](runtime-soak-plan.md#228-实机记录)分批记录。冒烟、五小时强化、分组诊断和 Linux 压力测试均单独留证，正式计量为零。历史 [2.1.0 补验](mk-implementation.md#210-发布后补验) 和 [2.2.0 正式候选](workbench-2.2-release.md)须分别留存一整轮记录。

[本轮分项记录](runtime-progress.md#m3-07-补充验证)包括 Windows 强化、发行版入口演练、源码联装和 Linux Core 压力测试。

## 测量范围

[长稳探针](../tests/soak/workbench.cpp) 直接链接工作台的 `plugin_runtime_external_workbench`，在一个 Qt 事件循环中打开真实工作区，装配安装树中的桌面、日志和管理器。[独立采集器](../tools/start-runtime-soak.ps1) 启动隔离副本，观察其进程信息。探针和正式启动器的摘要分别记录。这里覆盖 Workbench 的打开、实际角色撤挂、业务服务和关闭屏障。正式 `workbench.exe` 的启动参数、托盘交互和安装器升级仍由[发行验收](independent-host.md#220-发行验收)单独验证。

从 2.2.10 起，工作台和探针链接同一份[进程清单](../app/plugin_workbench/workbench.manifest)。构建测试从两个可执行文件分别提取嵌入资源，核对分段堆声明与普通启动权限。采样时点、资源门槛和判定程序不变。对照结果与取舍见 [ADR 0017](adr/0017-workbench-heap.md)。

复用 [DocumentWork](../tests/host/continuity/document_work.hpp) 持有真实编辑器、导出器实例和跨全程的异步服务调用。每分钟通过同一服务引用检查全文并编辑一次。每十分钟按桌面、日志、管理器的顺序轮换一个角色，确认其离线后再编辑，把当前草稿原子提交到唯一编号的导出文件，然后恢复角色并复核内容。桌面轮要求旧窗口已经撤销，后台仍能编辑和导出。日志轮要求旧写入入口失效。每次恢复只允许目标角色取得新的实例身份。运行中独立核对内核生命周期事件的连续序号、失败计数和日志标记的递增。导出使用可复算的夹具数据，无需模型、真实用户内容或网络。

主线探针在写入每条日志后统一处理 2 秒 Qt 事件再采样。冒烟每 3 秒一轮，强化及正式档仍按绝对期限每分钟一次。此处对齐三个模式的采样时点，避免在开始页完成实例灯刷新前读取页面。发行版一键入口始终使用对应标签源码。[2.2.8 实测与时序对照](runtime-soak-plan.md#静止点复现与采样修正)。

## 五小时强化测试

该档使用同一个 Windows x64 工作台探针、同一批三角色，在交互式桌面运行 300 分钟。最初 60 分钟预热，后续 240 分钟单独观察资源趋势。以下规则在采集前固定。

| 检查 | 通过条件 |
| --- | --- |
| 身份与时钟 | 起点加 300 份分钟快照，宿主单调时钟、外部秒表和 UTC 从起点至末拍均满 5 小时，预热后均满 4 小时。每拍计划偏差及相邻间隔偏差最多 15 秒。监测进程独立，宿主 PID、启动时刻和所有制品摘要不变。 |
| 业务与退出 | 30 轮停启和唯一导出，三角色各 10 轮。在每个采样点处理 2 秒 Qt 事件后读取快照。预热后与同角色预热末轮比对窗口、可达 QObject、租约及绑定，要求一致。核对业务身份、生命周期游标、日志、草稿、退出屏障及正常退出码。 |
| 资源 | 预热后每 60 个样本取一次中位数，比较首末窗口。私有字节、句柄和线程的增量上限与正式档相同，任何指标在四个窗口中严格递增则失败。 |
| 隔离 | 仅 `--stress` 接受强化记录。起始记录、每个快照及退出回执均须匹配强化标记。报告 `stressMinutes=300`、`stressExports=30`，正式 `measuredMinutes` 与 `measuredExports` 均为 0。 |

[首次五小时实测](runtime-progress.md#windows-同进程强化)和[桌面修复后的整轮复验](runtime-progress.md#修复后的五小时强化)均跑满时长，触发私有内存四窗持续上升的判定。分别下载作业的原始记录执行下方命令，应得到退出码 1 和 `privateBytes 持续增长`。请保留原始样本，复核报告写到另一个尚不存在的文件。

以下步骤用于复现历史联装。三个角色的源码锁定 WorkbenchHost 2.2.0，须选择对应的 Loom 提交。[2.2.1](workbench-2.2.1-release.md)、[2.2.2](workbench-2.2.2-release.md) 和 [2.2.4](workbench-2.2.4-release.md) 使用预编译角色包，均未做正式长稳测试。

在 [Workbench SDK artifact](../.github/workflows/sdk-artifact.yml) 手动入口填入[该批三个角色提交](runtime-progress.md#复跑与交接)。复现[历史五小时结果](runtime-progress.md#修复后的五小时强化)时仅把 `desktop` 替换为 `3f397687eeda4aaa390694ab5090be17bef23438`。只启用 `runtime-stress`，关闭升级演练，留空 AI 输入。工作流先检查 SDK、联装和三轮冒烟。强化步骤上限 310 分钟，整个作业上限 355 分钟。失败时保留现有记录，禁止拼接重跑。下载 `source-integration-evidence`，分别核对 `soak-smoke` 和 `soak-stress` 两个目录。

```powershell
python tools/runtime_soak.py C:/review/soak-stress --stress --report C:/review/recheck-01.json
if ($LASTEXITCODE -ne 0) { throw 'Five-hour review failed.' }
```

本地复跑时用同源工作台运行树和探针调用下文的采集器，将 `-Smoke` 换为 `-Stress` 并指定全新输出目录。只有强化档使用这个参数。

## 正式发行版的一键入口

[一键脚本](../tools/invoke-runtime-soak.ps1)默认只预检，不安装或卸载软件。先核对官方发行标签、提交与下载摘要，再通过 `-Tag` 指定该标签。仓库须有对应的本地标签和 Git 对象。安装器、`verification.json` 和同级的 `fresh-install/evidence/recovery.json` 须来自该次候选。脚本检查指定标签的源码版本、契约及三个角色，验收报告不能自行指定要执行的提交。

在仓库根目录使用 64 位 PowerShell 7、Git 和 Python 3。先将示例路径换为本机路径。每次使用**尚不存在且位于安装目录之外**的结果目录，失败时也保留该目录。

```powershell
$inputs = @{
    Tag          = 'v2.2.10'
    Runtime      = 'C:/review/installed'
    Installer    = 'C:/review/Loom-2.2.10-windows-x64-setup.exe'
    Verification = 'C:/review/candidate/verification.json'
}
./tools/invoke-runtime-soak.ps1 @inputs -Output C:/review/check-01
```

示例中的版本须替换为实际受验版本。例如复核 [2.2.8 的原始候选记录](workbench-2.2.8-release.md#正式附件)时使用 `-Tag v2.2.8` 及其安装器。该版正式探针使用 200 毫秒采样时点。2.2.9 起统一为 2 秒。2.2.10 的应用和探针均声明使用[分段堆](adr/0017-workbench-heap.md)。各批样本不得拼接。

预检复用[候选规则](../tools/platform-release-verification.ps1)与[恢复回执](../tools/installer-recovery.ps1)。核对标签提交、契约 9、安装器、必测清单、角色锁、包内 DLL 和安装副本。新装回执绑定 `workbench.exe` 和整个 `system` 目录。另记录 9 份本地运行库的摘要，缺一即停。运行结束后再核对隔离副本。运行库前后相同只能说明本轮文件一致，其发行来源仍须由安装器及安装记录确认。

演练、强化及正式采集还需要交互式 Windows x64 桌面、MSVC 19.44.35222.0 的 x64 开发终端、CMake、Ninja 与 Qt 5.15.2。将环境变量 `PLUGIN_RUNTIME_QT5152_ROOT` 指向 Qt 的 `msvc2019_64` 目录。入口从标签提交新建临时工作树，使用 `ela-msvc-release` 构建探针，调用该提交的原采集器，再用当前复核器验收。工作树自动清理，原安装目录保持不变。

| 模式 | 执行与证据 |
| --- | --- |
| 省略模式 | 只预检，生成 `summary.json`，不启动探针。 |
| `-Rehearse` | 只做三次轮换。保留 `build.log`、`collector.log`、`evidence/`、`review.json` 和 `summary.json`。正式计量为零。 |
| `-Stress` | 预热 60 分钟，连续观察 240 分钟。正式计量为零。保留与演练相同的原始记录和报告。 |
| `-Collect` | 仅供正式实测。确认 M3-06、当批预检、演练和强化已通过，使用独立 Windows x64 实机、普通测试账号，预留连续 25 小时以上。 |

```powershell
./tools/invoke-runtime-soak.ps1 @inputs -Output C:/review/trial-01 -Rehearse
python tools/runtime_soak.py C:/review/trial-01/evidence --smoke
./tools/invoke-runtime-soak.ps1 @inputs -Output C:/review/stress-01 -Stress
python tools/runtime_soak.py C:/review/stress-01/evidence --stress
```

正式补测时使用单独的新目录，只指定 `-Collect`，离线复核时不传模式选项。三个采集模式互斥。执行前检查空闲磁盘空间及电源设置。启动后不要切换该桌面会话或更新制品。先检查进程退出码，再核对 `summary.json` 中的模式、阶段、状态、工具链、制品及复核器摘要。自动通过仅覆盖当次模式。发生中断或失败要保留日志和原始记录，排查后整轮重跑。日志中可能含有本机路径，归档时注意脱敏。

## 同源候选的手动入口

以下步骤用于构建提交与候选报告完全相同的工作树。已正式发布的版本优先使用上方一键入口。

1. 在隔离 Windows x64 实机使用普通测试账号和交互式桌面，禁用睡眠、自动重启和计划升级。预留 25 小时以上连续运行时间和充足磁盘空间。使用 PowerShell 7、Python 3、Qt 5.15.2 和配套的 Release MSVC x64 环境。不要共享生产工作区。
2. 完成 [M3-06 四仓联装](independent-host.md#验收入口)，锁定同一修订生成的安装器、`verification.json`、三个角色及安装目录。安装器验证须通过 `Assert-PlatformReleaseVerification`。人工核对候选来源、探针构建日志和实际安装目录，保留完整候选及构建提交。变更二进制、包、契约或机器后另开新目录。
3. 从同一干净提交的已配置工作台 Release 构建树构建探针。需启用 `BUILD_TESTING`。安装器不分发探针。

```powershell
cmake --build --preset ela-msvc-release --target plugin_runtime_soak_probe
$probe = 'build/ela-msvc-release/bin/plugin_runtime_soak_probe.exe'
```

### 先核对三个角色的 DLL

分别记录安装目录和归档的摘要，仍可能接受同版本、不同构建的 DLL。采集器在启动探针前、离线复核器在读取证据时，都按默认角色清单将包内唯一的根目录 DLL 与安装副本逐块对照。预检只检查这三对文件，候选来源、安装器与归档锁仍由正式流程核验。

预检时应使用包含新版复核器的工作树。原发行采集器与探针仍从对应发行提交构建和运行。

```powershell
python tools/runtime_soak.py C:/review/installed --check-roles
if ($LASTEXITCODE -ne 0) { throw 'Role check failed.' }
```

### 三次轮换的功能冒烟

将路径替换为当次四仓联装输出。只采 4 个快照、3 次真实轮换，计量分钟与正式导出数均为零。正式复核命令会拒绝这组记录。

```powershell
./tools/start-runtime-soak.ps1 -Runtime C:/review/source-integration/runtime -Probe $probe -Output C:/review/smoke-01 -Smoke
python tools/runtime_soak.py C:/review/smoke-01 --smoke
```

### 同源候选的正式采集

主线采集器也要求显式选择模式。下列正式采集命令在 [SOAK-04](runtime-soak-plan.md#执行顺序) 确认 M3-06 通过后使用。使用未占用的新证据目录。脚本不会修改原安装目录。采集器先复核安装器和预装包锁，再逐分钟复算制品摘要。持续运行时保留进程、桌面会话及输出目录。工作台日志停用不影响系统采样。

```powershell
./tools/start-runtime-soak.ps1 -Runtime C:/review/installed -Probe $probe -Installer C:/review/candidate.exe -Verification C:/review/verification.json -Output C:/review/soak-01 -Collect
python tools/runtime_soak.py C:/review/soak-01
```

## 自动验收与失败排查

- 采集器在取得完整退出回执后自动复核。离线运行时可加 `--report <新文件>`，工具拒绝覆盖已有文件。通过要求复核器退出码为 0，报告为 `status=passed`。一键入口还要求 `summary.json` 的模式正确、阶段为 `review`、结果为 `passed`。仅做预检时阶段为 `preflight`。
- 若采集未完成，先查日志和最后一份回执，缺少复核报告不能判为通过。若发行采集器写完退出回执后拒绝结果，一键入口会保留其失败并继续用当前工具复核。任一复核失败都会使整轮失败。
- 同角色静止点偏差和资源增长都记入 `review.json` 的 `violations`。记录完整时，报告列出每处偏差的轮次、角色、分钟、基线和实测值，以及三项资源的全部窗口中位数、首末差和上限。任一偏差仍使复核退出 1，正式分钟和导出均记 0。缺样、错模式、换包、导出不符或退出未确认等情况直接拒绝，不从无效记录生成资源曲线。
- `privateBytesByMinute` 按轮换目标和 `noRotation` 分组。每个计量分钟减去上一分钟的私有字节数，保留条数、合计和中位数。分组合计相加等于末样本与预热结束点之差，资源门槛仍比较首末窗口的中位数。

## 证据清单与门槛

| 文件 | 复核内容 |
| --- | --- |
| `run.json`、`verification.json`、`runtime/` | 平台、模式、独立监测 PID、目标 PID 及启动时刻、安装器、报告、探针、工作台、三个归档和 DLL 的 SHA-256。留存同批安装器和报告原件。 |
| `samples.jsonl` | 起点加 1,500 条分钟记录。宿主单调时钟、外部秒表与 UTC 时间共同核对采样间隔、暂停与时长。每行含 Windows 私有字节、句柄、线程、Qt 窗口、应用及顶层窗口对象树去重计数、租约、绑定、模块代次、实例与 epoch、生命周期游标、日志标记及草稿摘要。 |
| `workspace/export-*.txt` | 预热 6 次、正式 144 次，三个角色各 48 次正式轮换。逐个复算内容并拒绝缺号、重号和未登记导出。 |
| `exit.json` | 收到末样本后外部进程才确认收尾。导出调用和观察者结算，工作台确认关闭、释放内核与会话，调度器成功关闭，最后验证进程正常退出、时间序列摘要及最终制品。 |

按[既定口径](plugin-runtime-1.0.md#part-15)，第 60 分钟结束预热，计量第 61 到 1,500 分钟。两端实测时长必须满 24 小时。每个时钟相对起点的计划偏差与相邻间隔偏差均最多 15 秒，时钟不能倒退。采集器等候一条回执最多 100 秒，末回执至退出最多 60 秒。超时仅使本次失败。

- 首末两个小时各取 120 个分钟值。私有字节中位数净增上限取初值的 10% 和 32 MiB 的较大者，句柄与线程的上限分别为 10 和 2。额外检查按顺序划分的 12 个两小时窗口。任一指标的中位数全程严格递增时暂停签核，定位后重测。
- 同一角色恢复后，窗口、QObject、租约和绑定数量与预热最后一轮同角色的静止点一致。QObject 计数只覆盖应用及顶层窗口可达的对象树。模块驻留按三个实际模块的代次与 DLL 摘要核对。业务和未轮换角色保持原实例和 epoch。
- 任一关键读数缺失、PID 或启动时刻变化、制品更换、断序、意外隔离、退出未确认或复核失败都保留现场。找到原因后整轮重跑，不拼接旧记录。独立保存机器和构建凭据、原始证据与复核结果。离线工具只能判断记录一致性，不能证明采集主机身份或证据来源。

任何有 Python 3 的环境均可用 `python -m unittest discover -s tests/soak -v` 检查[离线复核器](../tools/runtime_soak.py)。测试在临时目录构造正反例，覆盖缺样、换进程、换包、时钟异常、旧代复活、资源阈值、草稿损坏和不完整退出，不计入真机验收。

预检及拒绝用例可用 `pwsh -NoProfile -File tests/soak/invoke_runtime_soak.ps1` 离线执行。该测试临时创建仓库与模拟发行材料，不启动工作台。

## Linux Core 压力测试

使用 GCC 插桩构建单独验证生命周期、资源回收与故障路径。下列三个强化参数均为显式选择，原有 CTest 轮数不变。命令使用静态 Core，不加载 Windows 角色，不计入正式长稳。

```bash
set -euo pipefail
cmake --preset core-gcc-sanitize
cmake --build --preset core-gcc-sanitize --target plugin_runtime_resource_cycles_tests plugin_runtime_fault_gates_tests plugin_runtime_lifecycle_model_tests
bin=build/core-gcc-sanitize/tests
out=$(mktemp -d)
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
export LSAN_OPTIONS=use_stacks=0:use_registers=0
"$bin/plugin_runtime_fault_gates_tests" --stress
for mode in update inject stop; do
    "$bin/plugin_runtime_resource_cycles_tests" "$mode" --stress > "$out/$mode.csv"
done
python3 tools/check_lifecycle_model.py "$bin/plugin_runtime_lifecycle_model_tests" --profile stress --timeout 90 --output "$out/trajectories"
```

- 五个确定性闸门各 1,000 轮。更新、注入、启停各在一个进程中连续 100,000 轮。每 100 轮采样一次，另留关闭行。各场景共 1,001 行，末行要求实例、子项、绑定、租约、监听、活跃投递、调用、未完成任务和队列归零，启动与清理次数相等。
- 生命周期用 200 个种子各 5,000 步，两个独立进程逐步重放。另在 `core-gcc-debug` 预设下重新构建同一测试，换新目录跑同一档，逐种子比较解压后的轨迹。
- 强化场景均须退出 0，不能有检测器报告。全量插桩套件的 46 项故障保留另按[逐例清单](p1-memory.md#m3-04-资源曲线与逐例复核)核对，不套用到强化场景。

## 本轮短测

[合并 #132 后](runtime-progress.md#合并-132-后的回归)，用正式 2.2.0 的三个角色包在临时目录展开各自 DLL，先按包清单核对摘要，再用 `python -O` 执行预检。逐一改动三个副本的首字节和末字节，另改动桌面 DLL 的第一个 1 MiB 分块边界两侧。每次只改一个字节，长度不变。8 次均退出 1 并指明对应角色，恢复原件后通过。此项只核对文件。

[主线联装 50279550083](https://github.com/03PIE-Eve/Loom/actions/runs/50279550083) 用同批源码重建的三个角色完成预检。PID 6772 下的三轮轮换、导出及退出回执复核通过。把该批桌面 DLL 换入正式包的临时对照目录，即使同步更新文件摘要，复核仍拒绝混用。冒烟记录按正式模式核验时也被拒绝，正式计量为 0 分钟、0 次导出。

[Windows 作业 50207988418](https://github.com/03PIE-Eve/Loom/actions/runs/50207988418)在 PID 956 下记录起点和三轮停启，保留三个导出、制品及完整退出回执。解压 `source-integration-evidence` 后运行 `python tools/runtime_soak.py <解压目录>/soak-smoke --smoke`。下载后的离线复核同样通过，正式计量分钟数和正式导出数均为 0。M3-07 A、B 继续待验。

## 等间隔堆快照的边界

[主线回归](runtime-progress.md#合并-136-后的回归)只执行三轮冒烟。此前的[等间隔对照](runtime-progress.md#重挂分配栈与中断样本)在完整采集前中断，原始片段只供诊断，不拼接续测。五小时强化使用原探针和外部进程。另在独立诊断分支使用同一工作台、契约 9 和同一对日志、管理器包，分别启动只编辑、只重挂桌面、只重挂日志、只重挂管理器和原轮换五组独立进程。每分钟都编辑，每十分钟都导出。被跳过的轮换保留原槽位，桌面从第 10 分钟起、管理器从第 30 分钟起每隔 30 分钟重挂。比较相同槽位、相同阶段和相同预热时长，单独报告加速预跑。

记录停用前、离线、恢复、稳定后及下一分钟的默认堆活动块、空闲块、区域提交、文本和进程私有字节。保留最后一次有效读数后才允许在诊断进程清理图片缓存、请求堆回收、关闭宿主并再次观察。堆遍历覆盖范围有限，不能用进程私有字节减去默认堆活动字节推算泄漏。另用分配栈定位留存的调用点，不把带栈跟踪的开销计入常规验收。

上轮管理器的离线分配栈指向 QObjectResource 对应用退出信号的订阅。守卫先完成目标析构观察，在自身销毁时仅撤回该接收者的退出订阅，避免 Qt 5 将节点留到下次退出信号。保留应用停止时自动请求关闭的路径和原有销毁屏障。
