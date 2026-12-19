# PluginRuntime 扩展与工作区

PluginRuntime 加载与平台和工具链匹配的 `.pluginpkg`。包声明模块身份、版本、类型和运行时兼容性。安装时核对发布来源、身份和 SHA-256。原生扩展在工作台进程中运行，应选择可信来源。桌面插件提供搜索、安装、管理和更新日志界面。 [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela) · [Workbench SDK](sdk-consumer.md)

## 安装与工作区

按工作台版本选择原生包。工作台安装器不含通用服务、AI 套件或能力桥。跨契约升级前请先[备份工作区和用户数据](windows-installer.md#从-210-升级)。

| 工作台 | 工作台契约 | 五项通用服务 | AI 套件与能力桥 |
| --- | --- | --- | --- |
| [Loom 2.2.2](workbench-2.2.2-release.md)、[2.2.1](workbench-2.2.1-release.md) 和 [2.2.0](workbench-2.2-release.md) | 9 | [Platform 0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | [契约 9 配套与验收范围](ai-2.2-release.md)。不接受旧版原生包 |
| [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0) | 8 | [Platform 0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0) | [契约 8 B 批](ai-plugin-installation.md#在工作台-210-安装)。基础问答无需平台服务和桥 |

2.2.1 沿用为 2.2.0 构建的契约 9 包。工作台按[包契约](../contracts/workbench/package_compatibility.hpp)判定兼容性，仍需满足平台、ABI、Qt 工具链、服务及配套模块的要求。2.2.1 对可选包做了静态核验，实际联装记录见 2.2.0 的验收文档。2.2.2 的开始页会话联动需[单独更新 UI 0.14.1](ai-plugin-installation.md)并重启。

从对应的 Platform 发行页下载所需的 `.pluginpkg` 和 `SHA256SUMS`。在下载目录用 PowerShell 执行 `Get-FileHash .\*.pluginpkg -Algorithm SHA256`，按文件名逐项核对摘要，再在扩展管理器中逐个选取本地包。无需解压或安装开发契约。

- 调用业务能力时先装 Permission，再装 Capability。具体命令由业务插件提供。
- 受管任务的进度和取消需要 Task。持久化数据按需使用 Storage，追踪调用阶段按需使用 Observability。

五个服务包都可在同一镜像上[重建实例](#重建与恢复)，不支持跨镜像转移运行状态。

扩展包安装记录属于当前 Windows 用户。工作区通过 `session.yaml` 管理实例、启用状态和配置。启动时宿主按工作区声明装载所需模块。手动卸载有实例的普通扩展时，可选择保留或清除当前工作区的实例配置和启用状态。选择清除后，先保存工作区配置，再移除已安装包。重装时用包的默认配置创建实例。其他工作区保留原有配置，用户文档和会话历史由原应用管理。缺失引用可从扩展详情中单独移除。曾使用开发清单的工作区仍可通过 `--module <module.json>` 加载对应构件。

支持完整清理的扩展还会显示「卸载并删除插件数据」。Loom 关闭该扩展的实例，清理所有已登记工作区中的实例配置和启用状态，并调用扩展清理它保存的应用数据。原始文件和手动导出的文件会保留。旧工作区用支持此功能的 Loom 打开后才会纳入管理。支持范围和失败原因会显示在卸载对话框中。

同一发行更新工作台时使用原来的用户扩展目录。回退时恢复备份的扩展目录与对应版本的 `.pluginpkg`。

## 重建与恢复

从 Loom 2.1.0 起，扩展详情会根据当前实例提供两项操作。

- **重建工作区实例**（Recreate Workspace Instances）适用于声明支持重建且正在运行的插件。使用当前镜像重新创建已启用的实例，保留配置和停用项。操作前请保存插件内的临时编辑。
- **重试失败的实例**（Retry Failed Instances）只重试选中插件的失败实例。缺少依赖的实例仍会等待提供者，安装其他包不会自动重试无关故障。

若审阅后安装包或工作区已经改变，请刷新详情并重新核对操作。

## 空闲换版与重启

普通可信原生单包只有在新旧两代都声明 `replaceWhenIdle`、身份和来源匹配、版本递增、映像不同且无配套关系等条件满足时，才可申请在线换版。宿主还会核对状态交接与依赖范围，等待相关任务结束。确认前查看影响预览，提交后从宿主诊断窗口核对实际运行版本。

`recreate` 只允许在当前镜像上重建实例，停用插件也不会保证卸下 DLL。未声明时默认 `restartOnly`。预装角色与普通业务插件的更新方式不同，详见[宿主生命周期](independent-host.md)。

预装插件的已验证更新可以暂存为下一次启动的候选。工作台确认新组合可以正常启动后应用候选，失败时恢复已经确认的组合或安装器基线。平台版本更新由独立安装器执行。插件在线更新使用包声明的 GitHub 仓库身份和公开 Release 的兼容性清单。手动选择同源旧版本时，按预览确认后在下次启动生效。通过 GitHub 安装来关联没有来源记录的旧业务包时，安装预览会核对仓库旧版附件的摘要与当前安装，并要求新包声明同一仓库身份。桌面检查更新后会报告可用数量或失败原因。 [发行身份](adr/0001-distribution-and-release.md) · [工作区扩展](https://github.com/03PIE-Eve/Loom-Workspace-Extensions) · [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela)

## 切换桌面

宿主在下一次启动时加载选中的完整桌面，并验证窗口和服务就绪。若选中的桌面无法装配，宿主尝试恢复默认桌面。可以从程序目录运行以下命令，单次使用安装器附带的桌面修复选择。

```powershell
.\workbench.exe --safe-desktop
```

开发者可使用安装 SDK 中的模板构建业务扩展或桌面布局扩展。 [外部扩展开发](sdk-consumer.md)
