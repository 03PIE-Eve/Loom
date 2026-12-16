# 通用宿主 2.0 的开发与验收

[ADR-0004](adr/0004-independent-host.md) 调整了原 MK 的交付顺序。平台只需要 Loom 和三个预装角色的源码。默认发行仍有桌面，模型、AI 套件和实验运行时均可缺席。[工作台安装](windows-installer.md) · [配套 SDK](sdk-consumer.md)

## 模块边界

| 模块 | 唯一持有或决定的状态 | 上层可使用的入口 |
| --- | --- | --- |
| Core、Loader、Module、Replacement | 实例、依赖、租约、配置协调、映像代次、冻结和回退 | 原有 SDK，服务消费快照增加在途调用数 |
| HostWorkspace | 工作区会话、协调驱动、驻留工厂、真实运行来源及跨进程清理租约 | 管理器通过有期限的 WorkspaceAccess 查询并请求变更 |
| HostCatalog | 已安装选择、制品保护、提交日志和恢复 | ICatalog 管理已审阅归档。installed() 只读 |
| HostLifecycle | 影响范围、等待、取消、超时及终态 | 由工作台推进。管理器取得 ExtensionImpact 的值副本 |
| Workbench | Qt 事件循环、角色装配、退出屏障、换版提交顺序 | 托盘、最小诊断窗口及角色控制。关闭桌面保留会话 |
| 独立插件 | 桌面视图、扩展发现与审阅、日志归档、业务数据与任务 | 绑定当前代的服务与回执。原来的入口在实例退役后失效 |

第三方继续使用 PluginRuntime SDK 0.5.0。WorkbenchHost 2.0.0 是随产品配套的私有装配接口。契约 8 的所有原生包须使用匹配的共享 Core、动态 CRT、Qt 5.15.2 及 MSVC x64 工具链重建。语言资源沿用独立格式。宿主控制入口保持在可信装配层，普通插件没有目录写入权或直接装载候选的接口。

宿主在目录恢复前取得工作区保护，直到会话与内核关闭才释放。扩展管理器停止或重挂期间，其他进程仍不能将本工作区当作离线配置清理。默认桌面首次启动需通过安装完整性和可见性检查。成功启动后可将桌面、日志和管理器全部停用，从托盘或无托盘恢复窗口重新装配。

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

手动触发 Workbench SDK artifact 工作流时也可传入同一份 plugin-commits JSON。平台工作流在上游仓库按提交读取三个角色，提交必须可访问。host.live_update 使用三版真实业务插件，从审阅、确认进入更新，核对 A 到 B、C 失败恢复 B、冷启动、连续导出及草稿。platform.install_journal 独立模拟进程中断。platform.desktop_lifecycle 在同一宿主上检查 100 轮桌面、管理器和日志退出与重挂。

## 2.0.0 发行验收与边界

- [源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/49859442420)在 GCC 和 MSVC 下各通过 483 项 Core 测试。内存专项另行比对[故障保留基线](p1-memory.md)，有 46 项故障用例保留资源。
- [SDK 和四仓联调](https://github.com/03PIE-Eve/Loom/actions/runs/49859491701)通过 20 项 SDK 检查、1 项完整容量测试和 235 项联调。实测同镜像启停 1,000 次、64 个驻留槽的容量边界和同一宿主的 100 轮角色重挂。
- [Windows 发行候选](https://github.com/03PIE-Eve/Loom/actions/runs/49859485838)锁定三个 2.0.0 预装包，复验 23 项必测用例，并在普通用户账户下验证全新安装、从 1.1.0 升级、工作区恢复与卸载。[正式安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.0.0)与验收使用同一份文件。

目前只有空闲换版由 HostLifecycle 统一推进。配置操作走 WorkspaceAccess，角色控制走 Workbench。后续需要统一安装、启停、重建、更新、卸载与恢复的预览和回执。

可选增强与真实 DLL 换版已经分别验证。接下来需将文档、服务提供者和增强功能做成三个独立示例包，在同一工作区验证安装、换版、回退和卸载。连续 24 小时组合运行也待验证。AI 套件和研究插件单独验收。
