# 同一工作台进程的长稳采集与复核

[PluginRuntime 1.0 M3-07](plugin-runtime-1.0.md#part-12) 要求同一批候选、同一 Windows x64 进程预热 1 小时，再连续计量 24 小时。**本轮暂缓正式实测。** 冒烟、五小时强化和 Linux 压力测试均单独留证，正式计量仍为零。历史 [2.1.0 补验](mk-implementation.md#210-发布后补验) 和 [2.2.0 正式候选](workbench-2.2-release.md)各自留存一整轮记录。

## 测量范围

[长稳探针](../tests/soak/workbench.cpp) 直接链接工作台的 `plugin_runtime_external_workbench`，在一个 Qt 事件循环中打开真实工作区，装配安装树中的桌面、日志和管理器。[独立采集器](../tools/start-runtime-soak.ps1) 启动隔离副本，观察其进程信息。探针和正式启动器的摘要分别记录。这里覆盖 Workbench 的打开、实际角色撤挂、业务服务和关闭屏障。正式 `workbench.exe` 的启动参数、托盘交互和安装器升级仍由[发行验收](independent-host.md#220-发行验收)单独验证。

复用 [DocumentWork](../tests/host/continuity/document_work.hpp) 持有真实编辑器、导出器实例和跨全程的异步服务调用。每分钟通过同一服务引用检查全文并编辑一次。每十分钟按桌面、日志、管理器的顺序轮换一个角色，确认其离线后再编辑，把当前草稿原子提交到唯一编号的导出文件，然后恢复角色并复核内容。桌面轮要求旧窗口已经撤销，后台仍能编辑和导出。日志轮要求旧写入入口失效。每次恢复只允许目标角色取得新的实例身份。运行中独立核对内核生命周期事件的连续序号、失败计数和日志标记的递增。导出使用可复算的夹具数据，无需模型、真实用户内容或网络。

## 五小时强化测试

该档使用同一个 Windows x64 工作台探针、同一批三角色，在交互式桌面运行 300 分钟。最初 60 分钟预热，后续 240 分钟单独观察资源趋势。以下规则在采集前固定。

| 检查 | 通过条件 |
| --- | --- |
| 身份与时钟 | 起点加 300 份分钟快照，宿主单调时钟、外部秒表和 UTC 从起点至末拍均满 5 小时，预热后均满 4 小时。每拍计划偏差及相邻间隔偏差最多 15 秒。监测进程独立，宿主 PID、启动时刻和所有制品摘要不变。 |
| 业务与退出 | 30 轮停启和唯一导出，三角色各 10 轮。在每个采样点处理 2 秒 Qt 事件后读取快照。预热后与同角色预热末轮比对窗口、可达 QObject、租约及绑定，要求一致。核对业务身份、生命周期游标、日志、草稿、退出屏障及正常退出码。 |
| 资源 | 预热后每 60 个样本取一次中位数，比较首末窗口。私有字节、句柄和线程的增量上限与正式档相同，任何指标在四个窗口中严格递增则失败。 |
| 隔离 | 仅 `--stress` 接受强化记录。起始记录、每个快照及退出回执均须匹配强化标记。报告 `stressMinutes=300`、`stressExports=30`，正式 `measuredMinutes` 与 `measuredExports` 均为 0。 |

在 [Workbench SDK artifact](../.github/workflows/sdk-artifact.yml) 手动入口填入[三个正式角色提交](runtime-progress.md#复跑与交接)，只启用 `runtime-stress`，关闭升级演练，留空 AI 输入。工作流先检查 SDK、联装和三轮冒烟。强化步骤上限 310 分钟，整个作业上限 355 分钟。失败时保留现有记录，禁止拼接重跑。下载 `source-integration-evidence`，分别核对 `soak-smoke` 和 `soak-stress` 两个目录。

```powershell
python tools/runtime_soak.py C:/review/soak-stress --stress
if ($LASTEXITCODE -ne 0) { throw 'Five-hour review failed.' }
```

本地复跑时用同源工作台运行树和探针调用下文的采集器，将 `-Smoke` 换为 `-Stress` 并指定全新输出目录。只有强化档使用这个参数。

## 准备

1. 在隔离 Windows x64 实机使用普通测试账号和交互式桌面，禁用睡眠、自动重启和计划升级。预留 25 小时以上连续运行时间和充足磁盘空间。使用 PowerShell 7、Python 3、Qt 5.15.2 和配套的 Release MSVC x64 环境。不要共享生产工作区。
2. 完成 [M3-06 四仓联装](independent-host.md#验收入口)，锁定同一修订生成的安装器、`verification.json`、三个角色及安装目录。安装器验证须通过 `Assert-PlatformReleaseVerification`。人工核对候选来源、探针构建日志和实际安装目录，保留完整候选及构建提交。变更二进制、包、契约或机器后另开新目录。
3. 从同一干净提交的已配置工作台 Release 构建树构建探针。需启用 `BUILD_TESTING`。安装器不分发探针。

```powershell
cmake --build --preset ela-msvc-release --target plugin_runtime_soak_probe
$probe = 'build/ela-msvc-release/bin/plugin_runtime_soak_probe.exe'
```

### 先核对三个角色的 DLL

分别记录安装目录和归档的摘要，仍可能接受同版本、不同构建的 DLL。采集器在启动探针前、离线复核器在读取证据时，都按默认角色清单将包内唯一的根目录 DLL 与安装副本逐块对照。预检只检查这三对文件，候选来源、安装器与归档锁仍由正式流程核验。

补验已发布的 2.2.0 时，使用 `git worktree add --detach ../loom-220 v2.2.0` 建立干净工作树，在该工作树构建探针并执行原采集器。候选报告绑定其提交，不能换成当前主线。在含新版复核器的工作树执行以下预检，成功后再开始采集。结束后仍用新版复核器检查整个输出目录。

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

### 正式采集

使用未占用的新证据目录。脚本不会修改原安装目录。采集器先复核安装器和预装包锁，再逐分钟复算制品摘要。持续运行时保留进程、桌面会话及输出目录。工作台日志停用不影响系统采样。

```powershell
./tools/start-runtime-soak.ps1 -Runtime C:/review/installed -Probe $probe -Installer C:/review/candidate.exe -Verification C:/review/verification.json -Output C:/review/soak-01
python tools/runtime_soak.py C:/review/soak-01
```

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

## 本轮短测

[合并 #132 后](runtime-progress.md#合并-132-后的回归)，用正式 2.2.0 的三个角色包在临时目录展开各自 DLL，先按包清单核对摘要，再用 `python -O` 执行预检。逐一改动三个副本的首字节和末字节，另改动桌面 DLL 的第一个 1 MiB 分块边界两侧。每次只改一个字节，长度不变。8 次均退出 1 并指明对应角色，恢复原件后通过。此项只核对文件。

[主线联装 50279550083](https://github.com/03PIE-Eve/Loom/actions/runs/50279550083) 用同批源码重建的三个角色完成预检。PID 6772 下的三轮轮换、导出及退出回执复核通过。把该批桌面 DLL 换入正式包的临时对照目录，即使同步更新文件摘要，复核仍拒绝混用。冒烟记录按正式模式核验时也被拒绝，正式计量为 0 分钟、0 次导出。

[Windows 作业 50207988418](https://github.com/03PIE-Eve/Loom/actions/runs/50207988418)在 PID 956 下记录起点和三轮停启，保留三个导出、制品及完整退出回执。解压 `source-integration-evidence` 后运行 `python tools/runtime_soak.py <解压目录>/soak-smoke --smoke`。下载后的离线复核同样通过，正式计量分钟数和正式导出数均为 0。M3-07 A、B 继续待验。
