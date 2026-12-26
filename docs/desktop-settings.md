# 桌面与语言扩展

工作台向桌面提供用户级偏好位置。桌面决定外观、布局、快捷键以及账号入口。工作区的插件实例、启用状态和业务配置由 `session.yaml` 管理。Ela 的设置项和账号操作见其工作台指南。 [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela) · [扩展管理与账号](extensions.md)

## 关闭窗口与退出工作台

最小化会保留窗口。关闭窗口后，宿主撤下桌面并继续运行当前工作区。双击托盘图标或选 **Open desktop** 可重新打开当前桌面。托盘不可用时，恢复窗口会保留在前台。再次以普通模式打开同一用户目录下的同一工作区，会向该 Windows 登录会话中的现有进程发出唤醒请求。后启动进程的清单和命令行参数不会传给现有进程。

从托盘选择 **Host diagnostics** 可查看工作区修订、实例树、错误码和插件操作进度，也可单独停用或恢复日志与扩展管理器。2.1.0 可用 **Cancel pending operation** 取消正在等待的操作。操作开始执行后，能否取消以宿主回执为准。2.0.0 使用 **Cancel pending update**，只支持取消更新。驻留代次按进程统计，上限为 64，剩余 8 个或更少时提示重启。一次换版可能占用新代次，关闭窗口不会释放驻留镜像。选择 **Quit** 后宿主保存工作区并关闭内核。需要让前台脚本等待关窗退出时，可用 `workbench.exe --workspace "D:\Workspaces\Example" --exit-on-close`，该模式跳过托盘和工作区唤醒。请为自动测试使用独立工作区。

这些入口使用相同运行定义重新挂载实例。已加载的模块镜像仍然驻留。工作台初次安装需要配置完整的预装角色，损坏或缺失的制品仍需通过经验证的安装包修复。

## 工作台品牌

安装目录的 `system/branding/` 提供官方名称、署名与图标。将想定制的文件复制到 `%LOCALAPPDATA%\PluginWorkbench-79f2e725\branding\`，重启 Loom 后生效。修改 `brand.json` 中的 `name` 和 `studio` 可更换名称与团队署名。`mark-light.png` 用于浅色背景，`mark-dark.png` 用于深色背景，`app-icon.png` 用于工作台窗口。删除相应的本地副本可恢复随包默认值。

## 语言扩展

先在扩展详情查看 **Ela 桌面的运行版本**。Loom 2.2.10 安装器内置 Ela 2.2.9，建议配 [简体中文 1.0.4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.4)。已单独更新到 [Ela 2.2.10](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.10) 时建议配 [简体中文 1.0.5](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.5)。[版本对照](workbench-2.2.10-release.md#独立桌面与语言包)列出了两种组合的译文覆盖情况。

在首页 **未安装** 中选择语言包。若在线提供的版本与所需版本不同，可从上方对应发行页下载 `.pluginpkg`，在工作台中导入并核对来源与版本。启用简体中文后从托盘退出，再开工作台，检查首页设置和“管理组合”里的提示。

语言包通过用户扩展目录安装。显示语言在下一次工作台启动时加载。缺少扩展、扩展无法读取或缺少译文时使用所属组件的默认消息。 [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela)

语言包在 `package.json` 中用 `translations` 声明每份译文的目标模块。每个包提供一种显示语言，同一个模块在包中对应一个 UTF-8 JSON 文件。

```json
{
  "formatVersion": 1,
  "kind": "language",
  "moduleId": "example.language.fr",
  "version": "1.0.0",
  "locale": "fr",
  "name": "Français",
  "publisher": "Example",
  "translations": [
    { "id": "org.pluginruntime.desktop", "path": "l10n.desktop.fr.json" },
    { "id": "org.pluginruntime.desktop.logs", "path": "l10n.logs.fr.json" }
  ]
}
```

`l10n.desktop.fr.json` 直接保存消息 ID 与译文，例如 `{"settings.title":"Paramètres"}`。文件名使用 `l10n.<名称>.json`，其中名称由小写字母、数字、点、下划线或连字符组成。文件和清单放在同一级。译文保留 `%1` 等格式占位符和菜单助记键。使用 `cmake/WriteExtensionPackage.cmake` 打包，传入绝对路径参数 `PACKAGE_JSON` 和 `OUTPUT`。用户扩展目录接管安装记录和语言选择。语言扩展只提供数据，可独立开发和分发。

默认英文跟随功能维护。启动器保留 `app/plugin_workbench/i18n/messages.en.json` 中的启动提示，安装后从 `system/startup/messages.en.json` 读取。各内置插件在自己的 `i18n/messages.en.json` 维护默认文案，构建时同时写入插件包并复制到对应的模块目录。

| 组件 | 语言包目标 ID | 安装后的默认资源 |
| --- | --- | --- |
| 启动器 | `org.pluginruntime.startup` | `system/startup/messages.en.json` |
| Ela 桌面 | `org.pluginruntime.desktop` | `system/desktop/messages.en.json` |
| 运行日志 | `org.pluginruntime.desktop.logs` | `system/runtime-logs/messages.en.json` |
| 工作区扩展 | `org.pluginruntime.workspace.extensions` | `system/workspace-extensions/messages.en.json` |

修改模块目录中的英文资源后重启即可生效。修改一条文案时保留原消息 ID。当前语言包中匹配目标模块、消息 ID 和格式参数的译文优先显示。业务和第三方桌面插件也可随包维护自己的翻译。[SDK 本地化](sdk-consumer.md#插件本地化)
