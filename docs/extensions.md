# PluginRuntime 扩展与工作区

PluginRuntime 加载与平台和工具链匹配的 `.pluginpkg`。包声明模块身份、版本、类型和运行时兼容性。安装时核对发布来源、身份和 SHA-256。原生扩展在工作台进程中运行，应选择可信来源。桌面插件提供搜索、安装、管理和更新日志界面。 [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela) · [Workbench SDK](sdk-consumer.md)

## 安装与工作区

扩展包安装记录属于当前 Windows 用户。工作区通过 `session.yaml` 管理实例、启用状态和配置。启动时宿主按工作区声明装载所需模块。包从用户目录移除后，其他工作区在下次启动时会报告缺失引用，保留原配置以便补装相同模块。曾使用开发清单的工作区仍可通过 `--module <module.json>` 加载对应构件。

同一发行更新工作台时使用原来的用户扩展目录。回退时恢复备份的扩展目录与对应版本的 `.pluginpkg`。

## 更新和重启

预装插件的已验证更新可以暂存为下一次启动的候选。工作台确认新组合可以正常启动后应用候选，失败时恢复已经确认的组合或安装器基线。平台版本更新由独立安装器执行。插件的在线查询、安装、更新和日志入口分别由工作区扩展服务与桌面实现协作提供。 [发行身份](adr/0001-distribution-and-release.md) · [工作区扩展](https://github.com/03PIE-Eve/Loom-Workspace-Extensions) · [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela)

## 切换桌面

宿主在下一次启动时加载选中的完整桌面，并验证窗口和服务就绪。若选中的桌面无法装配，宿主尝试恢复默认桌面。可以从程序目录运行以下命令，单次使用安装器附带的桌面修复选择。

```powershell
.\workbench.exe --safe-desktop
```

开发者可使用安装 SDK 中的模板构建业务扩展或桌面布局扩展。 [外部扩展开发](sdk-consumer.md)
