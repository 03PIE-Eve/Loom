# M3-06 四仓联装核验

本页覆盖 [M3-06 验收 A](plugin-runtime-1.0.md#part-11)。[Windows SDK 工作流](../.github/workflows/sdk-artifact.yml)以 `plugin-commits` 固定 Runtime Logs、Workspace Extensions 和 Desktop Ela 三个完整提交。平台按当前 Loom 提交构建 SDK，再用[同一安装树](../tools/test-platform-sources.ps1)编译三个角色。联装使用三个实际角色包，普通业务由文档、提供者和增强包夹具提供。此组不启动 AI 或 LLM，不能替代验收 B。

## 对账顺序

1. [host.live_update](../tests/host/live/live_update.cpp) 从真实桌面管理入口执行七种动作。安装文档后立即开始导出，保持服务调用和暂存文件打开。随后安装 A，先成功重建，再注入同代重建失败。前一次须更新实例、沿用镜像并使旧上下文失效。后一次须让新装的增强包等待，显式恢复后才可用。停用 A 要撤下增强服务，重新启用时使用新引用。
2. 持有一次提供者调用，取消等待中的换版，原调用仍可完成。A 更新为 B，再令 C 在暂存输出后激活失败。核对失败和恢复回执的操作号、安装索引、映射摘要、登记代次及真实服务响应。最终的工厂记录 `11111232` 中，五次 A 对应安装、两次重建、恢复、启用。随后为 B、失败的 C 和恢复的 B。
3. 卸载增强包并移除其工作区引用后才提交导出。四次编辑都保留同一文档实例和代次。最终草稿保留四次追加，导出文件逐字节等于调用开始时的 16 字节快照。另一进程从同一目录重开，复核 B、文档服务和已卸载的增强包。
4. [platform.desktop_lifecycle](../tests/platform_update/staged_desktop_lifecycle.cpp) 在一个进程内停启并重挂桌面、日志和管理器 100 轮。每轮验证日志交接的序号、旧管理器和页面引用失效、后台任务完成以及会话和目标修订不变。后台实例全程只激活一次。
5. [mk_a.qt_capacity](../tests/qt/mk_capacity.cpp) 在另一个独立进程用同一映像启停 1,000 次。第 1 次与第 1,000 次停止后都只有一个驻留代、零实例。满槽时为 62 个退役代、1 个当前代、1 个失败候选。第 65 个镜像须在 `module.catalog` 被拒，当前版仍可挂载。关闭内核后实例为零，64 个镜像继续驻留。完整容量用例与 `capacity_smoke` 分开计数。

## 从同一工作流复核

下载该次运行的 SDK ZIP、`source-integration-evidence` 和 `sdk-checks`。解压后两份报告，保留角色包所在的 `packages` 目录。按该次运行的输入提供四个完整提交号。容量 CTest 须保留足够长的成功输出，工作流设置 `--test-output-size-passed 8192`。缺失的尾部记录无法证明关闭结果。

```powershell
$record = Get-Item source-integration-evidence/*/sources.json
python tests/host/check_integration.py --sources $record.FullName --capacity sdk-checks/sdk-capacity.xml --sdk $sdkZip --commit $loomCommit --plugins $pluginCommitsJson
if ($LASTEXITCODE) { throw '四仓回执与候选不一致' }
```

[核验器](../tests/host/check_integration.py)比对 SDK 契约号、候选提交和三份角色包的 SHA-256，并检查三个角色、平台及完整容量的 JUnit。缺少必测项、重复、失败、跳过、跨进程混用或回执不完整都会导致失败。核验通过后，同目录的 `integration.json` 记录 SDK、角色包和各 XML 的摘要、通过数、进程及实例身份。跨进程比较时须同时使用运行编号与 PID。

[上一轮 Windows 记录](https://github.com/03PIE-Eve/Loom/actions/runs/50191139871)中三个角色分别通过 11、7、193 项，平台通过 24 项，完整容量测试通过 1 项。当时工作台未向 JUnit 转交子进程的成功回执，容量报告在 1,024 字节处截断。本轮增加的核验须以新工件为准。最新验收状态见[进展记录](runtime-progress.md)。
