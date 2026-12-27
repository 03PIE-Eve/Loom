# 通用宿主 2.2 的开发与验收

[ADR-0004](adr/0004-independent-host.md) 调整了原 MK 的交付顺序。平台只需要 Loom 和三个预装角色的源码。默认发行仍有桌面，模型、AI 套件和实验运行时均可缺席。[工作台安装](windows-installer.md) · [配套 SDK](sdk-consumer.md)

## 模块边界

| 模块 | 唯一持有或决定的状态 | 上层可使用的入口 |
| --- | --- | --- |
| Core、Loader、Module、Replacement | 实例、依赖、租约、配置协调、映像代次、冻结和回退 | 原有 SDK，服务消费快照增加在途调用数 |
| HostWorkspace | 工作区会话、协调驱动、驻留工厂、真实运行来源及跨进程清理租约 | 管理器通过有期限的 WorkspaceAccess 查询并请求变更 |
| HostCatalog | 已安装选择、制品保护、提交日志和恢复 | ICatalog 管理已审阅归档。installed() 只读 |
| HostLifecycle | 影响范围、等待、取消、超时及终态 | 工作区会话按操作号推进，管理器只能提交意图、观察或申请取消 |
| Workbench | Qt 事件循环、角色装配、退出屏障、换版提交顺序 | 托盘、最小诊断窗口及角色控制。关闭桌面保留会话 |
| 独立插件 | 桌面视图、扩展发现与审阅、日志归档、业务数据与任务 | 绑定当前代的服务与回执。原来的入口在实例退役后失效 |

Loom 2.2.11 与三个配套角色使用 [PluginRuntime SDK 1.0.0](sdk-consumer.md) 和工作台契约 9。工作台提供 WorkbenchHost 2.2.11，管理器和桌面使用 Workbench SDK 2.2.7 构建，运行日志沿用 2.2.0 版工具包。WorkbenchHost 是随产品配套的私有装配接口。原生包须使用匹配的共享 Core、动态 CRT、Qt 5.15.2 及 MSVC x64 工具链重建。语言资源沿用独立格式。宿主控制入口保持在可信装配层，普通插件没有目录写入权或直接装载候选的接口。

宿主在目录恢复前取得工作区保护，直到会话与内核关闭才释放。扩展管理器停止或重挂期间，其他进程仍不能将本工作区当作离线配置清理。默认桌面首次启动需通过安装完整性和可见性检查。成功启动后可将桌面、日志和管理器全部停用，从托盘或无托盘恢复窗口重新装配。

## 工作区插件生命周期

[ADR-0009](adr/0009-workspace-lifecycle.md) 记录了 2.1.0 的七类工作区操作。源码联调需要用同一版 WorkbenchHost SDK 重建三个预装角色。

受信管理器从 WorkspaceAccess 取得 inventory 或 inspect，按 WorkspaceChange 请求只读 preview。确认后的 submit 重新核对制品摘要、配置修订、代次和影响范围。宿主在调度线程等待安全点，按操作 ID 提供 observe、cancel 和 completion。请求取消后仍要取得终态。工作区只保留最近 128 个终态，不持有已结算的执行器和下载目录。

| 操作 | 运行及持久化语义 |
| --- | --- |
| Install | 单包与配套包共用暂存事务。准备运行定义，绑定新旧目标，保存成功后才发布索引。 |
| Enable、Disable | 调整已配置实例的启用意图。保留业务数据和未选中的故障，禁用提供者时强依赖消费者等待。 |
| Recreate | 只重建声明支持的已启用实例。沿用驻留镜像和配置，等待旧实例完成清理。 |
| Update | 新旧两版均满足在线条件时执行受控换代。需要重启时，已安装版本与运行版本分别显示。 |
| Uninstall | 默认保留配置与数据。删除本工作区引用和彻底删除插件数据是两个独立的确认选项。 |
| Recover | 只重试指定插件的故障实例。进程中断后的目录事务恢复在启动阶段先行处理。 |

PluginSnapshot 分列安装选择、启用意图、运行实例、更新进度和资源驻留。没有活动实例时 runningVersion 为空。停用后 DLL 可能仍然驻留。候选失败后可同时看到恢复的旧版本、更新失败和相应操作号。桌面、日志与管理器自身的挂载和退出仍由 Workbench 处理，最小宿主保留独立恢复入口。

## 一次受控更新

在普通业务或服务包的 package.json 中选择更新方式。省略时按 restartOnly 处理。下面的声明适用于无需业务状态交接的可信原生插件。

```json
{
  "lifecycle": "replaceWhenIdle",
  "stateTransfer": false
}
```

1. 管理器审阅归档和已安装摘要。当前代与新代均须选择空闲换版，模块、插件、种类、来源和工作台契约必须匹配，版本递增，映像内容不同。此路径限定为无配套的单个包。预装角色保留重启后试用与回退。recreate 仅说明实例重建能力，不能授权换映像。
2. 工作台按运行定义计算子树和依赖闭包。预览包含实际受影响实例、是否需要等待和 SHA-256 指纹。用户确认后复核工作区修订、安装摘要、代次及成员，准备冻结后再次比对。未受影响的消费者可以继续调用同一服务。
3. 操作等待最长 120 秒，排队期间不占目录写锁。可从宿主诊断请求取消。开始切换后以底层事务的最终回执为准。宿主退出先等待该回执。等待超时保留旧版。
4. 在独立制品目录校验候选，按同一逻辑别名构造配置。声明 stateTransfer 为真时两代均须实际提供状态模式，兼容性由原替换事务核验。候选失败时以恢复结果为准，恢复旧版仍向调用者报告更新失败。
5. 内存提交后先验证运行来源，再发布驻留登记、保存工作区，最后原子发布安装索引。启动时按 catalog.pending.json 核对前后索引和配置摘要。索引未发布且现场可识别时恢复旧配置。发现外部编辑则停止自动覆盖，保留恢复材料。目录查询不会触发回收。

Qt 映像退役后可继续驻留。上限为 64 个未卸载代次，剩余 8 个时提示重启。实例停止、映像退役与 DLL 物理释放独立记账。限可信原生插件，生成代码的进程隔离与安全执行留在后续工作。

## 验收入口

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug
ctest --preset core-gcc-debug --output-on-failure
cmake -P tests/platform_update/generic_payload.cmake
```

将预设换成 core-gcc-release 可重复验证优化构建。host.lifecycle 覆盖等待、超时、请求取消与真实结算。host.continuity 系列覆盖未保存文档和持续导出、失败恢复、直接绑定的反例及重复启停。它们可在完全没有 AI 包的环境运行。

在 Windows 上先构建同一修订的工作台 SDK。按[开发环境](development.md)配置编译器、PLUGIN_RUNTIME_WORKBENCH_SDK 和 PLUGIN_RUNTIME_QT5152_ROOT。将三个干净的插件仓检出至同一父目录，再在 Loom 根目录运行以下 PowerShell 命令。

```powershell
$pins = @{}
$plugins = (Get-Content -Raw app/plugin_workbench/bundles/default-plugins.json | ConvertFrom-Json).plugins
foreach ($plugin in $plugins) {
    $repo = Join-Path .. ($plugin.repository.Split('/')[-1])
    $pins[$plugin.role] = git -C $repo rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw "Missing revision for $repo" }
}
./tools/test-platform-sources.ps1 -PluginRoot .. -ExpectedCommits ($pins | ConvertTo-Json -Compress)
```

手动触发 Workbench SDK artifact 工作流时也可传入同一份 plugin-commits JSON。平台工作流在上游仓库按提交读取三个角色，提交必须可访问。

### 七类操作与独立业务包验收

[host.live_update](../tests/host/live) 通过桌面使用的扩展管理入口安装文档包、提供者的三个版本和独立增强包。

1. 文档将未保存草稿写入临时文件。保持文件打开、服务调用在途，并继续编辑草稿。
2. 模拟提供者重建失败。安装增强包后它应保持等待，显式恢复提供者后才可使用增强功能。
3. 停用并启用提供者。持有一次服务调用时取消换版，确认原调用仍能完成。将 A 换成 B，再让 C 激活失败，检查服务响应和实际运行代均已恢复至 B。
4. 卸载增强包后提交导出。核对导出文件、最新草稿、文档实例 ID 和 epoch。第二个进程复核文档、B 和已移除的增强包。

下载四仓联调的 source-integration-evidence，先核对 sources.json 中的四仓提交，再查看 platform.xml 里的 host.live_update。platform.install_journal 单独模拟进程中断。platform.desktop_lifecycle 在同一宿主上检查 100 轮桌面、管理器和日志退出与重挂。

## 2.2.11 发行验收

[工作台与 SDK 2.2.11](workbench-2.2.11-release.md) 保持契约 9，预装 Ela 桌面 2.2.11、工作区扩展管理器 2.2.3 和运行日志 2.2.0。删除配置时同步重置安装记录。覆盖升级和保留配置卸载继续保留已安装扩展。[升级、修复与回退](windows-installer.md#从-2210-升级)

## 2.2.10 发行验收

[工作台与 SDK 2.2.10](workbench-2.2.10-release.md) 保持契约 9 和三个预装角色。工作台与长稳探针使用同一份[应用清单](adr/0017-workbench-heap.md)。全新安装、从 2.2.9 升级、损坏修复和回退已通过。[长稳预检与短演练](runtime-soak-plan.md#2210-实机记录)单独记录。

## 2.2.9 发行验收

[Loom 2.2.9](workbench-2.2.9-release.md) 与开发包来自同一提交，保留三个预装角色。Windows 安装器通过 27 项必测，包括从 2.2.8 升级、损坏修复和回退。[实机长稳](runtime-soak-plan.md#229-实机记录)按新批次独立记录。

## 2.2.8 发行验收

[Loom 2.2.8](workbench-2.2.8-release.md) 保留 2.2.7 的三个预装角色。工作台按实际服务连接划定空闲换版范围，在新代发布后重绑多端口消费者、工具和可选观察者。见[三项插件热更新](idle-service-updates.md)、[Materials 复验](materials-hot-update.md)与[升级回退](windows-installer.md#从-227-升级)。

## 2.2.7 发行验收

[工作台 2.2.7](workbench-2.2.7-release.md) 使用 Ela 2.2.9、运行日志 2.2.0 和工作区扩展管理器 2.2.2。宿主按[安装归属与实际消费者](adr/0015-suite-management.md)核对组合操作。预装角色更新请使用[完整安装器](windows-installer.md#从-226-升级)。

## 2.2.6 发行验收

[Windows 工作台 2.2.6](workbench-2.2.6-release.md) 使用 Ela 2.2.8、运行日志 2.2.0 和工作区扩展管理器 2.2.1。管理器负责下载和校验，桌面按校验状态展示进度，宿主接收已核验的本地安装器。旧版用户可[手动升级](windows-installer.md#从-225-升级)。

## 2.2.5 发行验收

[Windows 工作台 2.2.5](workbench-2.2.5-release.md) 使用 Ela 2.2.7、运行日志 2.2.0 和工作区扩展管理器 2.2.0。[Materials 0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0) 独立发布。空闲换版时保留可复用的消费者连接、撤销原提供方的旧引用，按[订阅边界](adr/0014-idle-update-subscriptions.md)重新绑定。

## 2.2.4 发行验收

[2.2.4 正式安装器](workbench-2.2.4-release.md)更新工作台和 Ela 桌面至 2.2.4，运行日志和工作区扩展管理器沿用 2.2.0。已验证全新安装、从 2.2.2 升级、损坏修复和回退。使用 [v83 会话与概览](start-page-v83-conversation.md)时建议[单独更新 UI 0.14.3](ai-plugin-installation.md#在工作台-228-安装)并重启。物理显卡与跨屏待手验，长稳和真实 LLM 测试暂缓。

## 2.2.2 发行验收

[2.2.2 正式安装器](workbench-2.2.2-release.md)更新工作台和 Ela 桌面至 2.2.2，沿用运行日志和工作区扩展管理器 2.2.0。已验证全新安装、从 2.2.1 升级、损坏修复和回退。开始页可独立显示绳结，[会话联动](ai-plugin-installation.md)需另装 UI 0.14.1。Windows 实机手验待完成。长稳和真实 LLM 测试暂缓。

## 2.2.1 发行验收

[2.2.1 正式安装器](workbench-2.2.1-release.md)包含 Ela 桌面 2.2.1、运行日志和工作区扩展管理器 2.2.0。已验证全新安装、从正式 2.2.0 升级、损坏修复和回退。长稳与 LLM 测试继续暂缓。

## 2.2.0 发行验收

[正式安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.0)与三个独立角色均为 2.2.0。[工作台发行记录](workbench-2.2-release.md)列出锁定的角色包、全新安装、从 2.1.0 升级、损坏修复与配套回退的证据。[SDK 与源码联装](runtime-progress.md#主线合并与回归)另行留证。[可选服务 0.2.0](platform-0.2-release.md)在契约 9 下单独验收五个服务包和无 AI 文档导出。实际 LLM 和同一 Windows 进程连续 24 小时运行仍待补测。

## 2.1.0 发行验收

- [Core 检查](https://github.com/03PIE-Eve/Loom/actions/runs/49979991259)在 GCC 和 MSVC 下各通过 483 项。内存专项中 437 项退出时无报告，46 项故障保留与[基线](p1-memory.md)相符。
- [SDK 与四仓联调](https://github.com/03PIE-Eve/Loom/actions/runs/49980007889)通过 20 项 SDK 检查、1 项完整容量测试和 235 项联调，覆盖同镜像 1,000 次启停、64 个驻留槽及三个独立业务包。
- [Windows 候选](https://github.com/03PIE-Eve/Loom/actions/runs/49983690811)锁定三个 2.1.0 预装包，通过 23 项必测用例，在普通账户下验证全新安装、从 2.0.0 升级、恢复与卸载。[正式安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)与候选摘要相同。
- [可选服务验收](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/49983782095)单独验证五个服务包和无 AI 文档导出。安装器不含这些服务。连续 24 小时组合运行[待补验](mk-implementation.md#210-发布后补验)。

## 2.0.0 发行验收与边界

- [源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/49859442420)在 GCC 和 MSVC 下各通过 483 项 Core 测试。内存专项另行比对[故障保留基线](p1-memory.md)，有 46 项故障用例保留资源。
- [SDK 和四仓联调](https://github.com/03PIE-Eve/Loom/actions/runs/49859491701)通过 20 项 SDK 检查、1 项完整容量测试和 235 项联调。实测同镜像启停 1,000 次、64 个驻留槽的容量边界和同一宿主的 100 轮角色重挂。
- [Windows 发行候选](https://github.com/03PIE-Eve/Loom/actions/runs/49859485838)锁定三个 2.0.0 预装包，复验 23 项必测用例，并在普通用户账户下验证全新安装、从 1.1.0 升级、工作区恢复与卸载。[正式安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.0.0)与验收使用同一份文件。

2.0.0 的证据仅覆盖当时的发行提交。
