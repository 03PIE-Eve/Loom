# Windows 安装包

下载 [Loom 2.2.11 Windows x64 安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe)和 [SHA-256 校验文件](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe.sha256)。本版安装器未做 Authenticode 签名。在下载目录打开 PowerShell，运行以下命令，确认结果与校验文件一致后再安装。

```powershell
Get-FileHash .\Loom-2.2.11-windows-x64-setup.exe -Algorithm SHA256
```

## 从 2.2.10 升级

1. 备份工作区、设置和插件数据，保留 [2.2.10 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.10)。核对新安装器的 SHA-256，另存未发送内容，从托盘完全退出 Loom。
2. 运行 2.2.11 安装器并选择原目录。在 **帮助 → 关于 Loom** 核对工作台版本，打开原工作区核对扩展和启用状态。安装器包含 Ela 桌面 2.2.11、工作区扩展管理器 2.2.3 和运行日志 2.2.0。可单独更新到 [简体中文 1.0.6](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.6)。
3. 需要修复预装角色时，退出后重跑同版安装器。回退前另存升级后新增的数据，保留配置卸载，再安装 2.2.10 并恢复对应备份。安装器会阻止直接覆盖降级。

**如果旧版卸载后仍有额外插件**，请先检查「已安装」列表。「未安装」中的内置推荐不会随卸载消失。覆盖安装会保留现有配置。希望恢复默认安装清单时，请先备份并安装 2.2.11，再用新版卸载器选择 **卸载并删除配置**，然后重新安装。此操作还会清除已登记工作区的插件配置。详见[卸载范围](#卸载-loom)。

[安装与回退验收](workbench-2.2.11-release.md#同批验证) · [发布文件及校验值](workbench-2.2.11-release.md#正式附件) · [安装 AI 套件](ai-plugin-installation.md#在工作台-2211-安装)

## 从 2.2.9 升级

1. 备份工作区、设置和插件数据，留存 [2.2.9 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.9)。核对下载文件的 SHA-256。保存未发送内容，从托盘完全退出 Loom。
2. 运行 2.2.10 安装器，选择原安装目录。在 **帮助 → 关于 Loom** 确认版本，重开工作区并核对插件实例和启用状态。Ela 桌面 2.2.9、工作区扩展管理器 2.2.2、运行日志 2.2.0 沿用原包。已安装的契约 9 插件可以保留。
3. 若预装角色损坏，退出后重跑相同版本的安装器。要回退时，另存升级后新增的数据，选择保留配置卸载，再安装 2.2.9 并恢复对应备份。安装器会阻止直接覆盖降级。

[2.2.10 安装、升级与回退验收](workbench-2.2.10-release.md#同批验证) · [发布文件及校验值](workbench-2.2.10-release.md#正式附件) · [已装 AI UI 的单独更新](ai-plugin-installation.md#在工作台-2210-安装)

## 从 2.2.8 升级

1. 备份工作区、设置和插件数据，保留 [2.2.8 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.8)。从托盘完全退出 Loom。
2. 核对下载文件的 SHA-256，运行 2.2.9 安装器，选择原安装目录。检查 **帮助 → 关于 Loom** 中的版本，重开工作区并核对扩展及数据。桌面 2.2.9、扩展管理器 2.2.2 和运行日志 2.2.0 沿用原包。
3. 修复预装包时重跑 2.2.9 安装器。若要回退，另存新增数据，选择保留配置卸载，再安装 2.2.8 并恢复配套备份。安装器会阻止直接覆盖降级。

[2.2.9 安装、升级和回退验收](workbench-2.2.9-release.md#同批验证) · [安装后手验](workbench-2.2.9-release.md#安装后手验)

## 从 2.2.7 升级

1. 保存工作，备份工作区、`%LOCALAPPDATA%\PluginWorkbench-79f2e725`、插件数据和原插件包。保留 [2.2.7 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.7)。
2. 从托盘完全退出，核对 SHA-256，运行 2.2.8 安装器并选择原目录覆盖安装。若工作台更新提示 `12002`，也可用此方法。请保留现有插件与配置。
3. 在 **帮助 → 关于 Loom** 确认 2.2.8。Ela 桌面 2.2.9、扩展管理器 2.2.2 和运行日志 2.2.0 维持原版。核对原工作区和插件实例。
4. 按需[逐包安装](idle-service-updates.md)。Tool Files 和 Compaction 可以单独更新。Observability 使用本地包。旧版已加载时，完成这些安装后统一退出并重开一次，再核对运行版本。
5. 预装包损坏时，退出后重跑 2.2.8 安装器。要回退则先另存新版数据，退出并卸载工作台，选择保留配置，再安装 2.2.7 并恢复对应的数据与原插件。直接覆盖降级会被阻止。

[工作台发行验收](workbench-2.2.8-release.md) · [Windows 手验](workbench-2.2.8-release.md#安装后手验)

## 从 2.2.6 升级

1. 保存工作，备份工作区、`%LOCALAPPDATA%\PluginWorkbench-79f2e725`、插件单独保存的数据和原插件包。保留 [2.2.6 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.6)。
2. 从托盘退出 Loom。核对上面的 SHA-256，运行完整安装器，选原目录覆盖安装。无需先卸载或清空插件。旧版更新若提示 `12002`，可直接使用此方法。
3. 打开原工作区，确认 **帮助 → 关于 Loom** 为 2.2.7。预装角色应为 Ela 桌面 2.2.9、工作区扩展管理器 2.2.2 和运行日志 2.2.0。安装或更新[简体中文 1.0.4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.4) 后，选择该语言并退出重开。
4. 在首页设置切换到 **应用图标与文件夹**。先核对原有实例、启停和设置，再试[整理与组合管理](plugin-management.md#用户入口)。旧安装没有新联装凭据，仍可单独管理。请勿为了分组而卸载重装。
5. 修复预装包可退出后重跑 2.2.7 安装器。若要回退，先另存新版数据，从托盘退出，在卸载时保留配置，再安装 2.2.6 并恢复与它对应的备份。直接覆盖降级会被阻止。

[安装、升级、损坏修复与回退结果](workbench-2.2.7-release.md) · [Windows 手验步骤](workbench-2.2.7-release.md#安装后手验)

## 从 2.2.5 升级

下文记录 2.2.5 到 2.2.6 的升级。当前版本见[从 2.2.10 升级](#从-2210-升级)。

如果点击左上角 Logo 后，绳结接近填满，随后弹出 `Could not connect to GitHub. (12002)`，先在 **帮助 → 关于 Loom** 核对工作台版本。该提示来自下载请求。旧版更新器仍使用原有下载逻辑，可直接运行 [2.2.6 完整安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.6)。

1. 保存工作，备份工作区、`%LOCALAPPDATA%\PluginWorkbench-79f2e725` 和插件单独保存的数据。保留 [2.2.5 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.5)与原插件包。
2. 从托盘退出 Loom，核对安装器 SHA-256，运行后选择原安装目录。无需先卸载，也无需删除工作区或扩展。
3. 重开原工作区，在 **帮助 → 关于 Loom** 确认 2.2.6。核对 Ela 桌面 2.2.8、工作区扩展管理器 2.2.1 和运行日志 2.2.0。保留的插件配置和工作区引用按原配置检查。
4. 若需修复预装包，退出后重跑 2.2.6 安装器。回退时另存新版数据，卸载时选择保留配置，再安装 2.2.5 并恢复对应备份。直接覆盖降级会被阻止。

后续更新发生临时超时时，最多重试两次，每次重新下载，进度从零开始。若仍超时，请检查代理和到 GitHub 发行附件的连接。参见[下载与安装验收](workbench-2.2.6-release.md)。

## 从 2.2.4 升级

以下记录 2.2.4 到 2.2.5 的升级。继续升级见[从 2.2.5 升级](#从-225-升级)。

1. 在托盘选择 **Quit**。备份工作区、`%LOCALAPPDATA%\PluginWorkbench-79f2e725` 和各插件单独保存的数据。保留 [2.2.4 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.4)及原扩展包。
2. 在原目录安装 2.2.5，重开工作区。核对工作台 2.2.5、Ela 桌面 2.2.7、运行日志及工作区扩展管理器 2.2.0，检查会话、草稿和插件启用状态。
3. 需要资料工具时，另行安装 [Materials 0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0)。若 0.5.0 已加载，请再退出并重开一次，核对实际运行版本。后续兼容版本支持[空闲时热更新](workbench-2.2.5-release.md#安装后手验)。
4. 建议直接更新扩展。管理器 2.2.0 若在保留引用卸载后、同一进程恢复另一版本时同时提示缺包和待重启，请先退出并重开工作台。仍提示缺包时检查文件和日志，避免误删数据。[已知问题](plugin-management-validation.md#225-发行复核)
5. 预装包损坏时退出并重跑 2.2.5 安装器。如需回退，先另存新版数据，卸载时保留配置，装回 2.2.4 及原插件，然后恢复对应版本的备份并重开工作区。不要让旧版直接打开新版数据。[恢复验收](workbench-2.2.5-release.md#安装与恢复)

## 从 2.2.2 升级

本节记录 2.2.2 升到 2.2.4 的步骤。继续升级见[从 2.2.4 升级](#从-224-升级)。

若已独立更新 Ela 2.2.3 后发现 AI 扩展无法重开，请安装完整的工作台 2.2.4。先保留插件及配置，重开原工作区核对扩展状态。[错误 126 的处置](ai-plugin-installation.md#windows-重启后出现错误-126)

1. 从托盘选择 **Quit**，确认 Loom 已退出。在安装目录外备份工作区、用户目录 `%LOCALAPPDATA%\PluginWorkbench-79f2e725` 和插件另存的数据。保留[原安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.2)与原扩展包。
2. 运行 2.2.4 安装器并选择原安装目录。核对工作台和 Ela 桌面为 2.2.4，日志和扩展管理器为 2.2.0。检查插件启用状态和草稿。工作台契约保持 9。
3. 若要使用 v83 会话、抽屉和状态动效，请在扩展管理器中单独更新 [Loom AI UI 0.14.4](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.4) 并重启。首次安装请先核对[配套依赖](ai-plugin-installation.md#22-系列安装依赖)。[验收步骤](windows-manual-checks.md#从安装到会话)
4. 预装包损坏时，退出后重跑同一安装器。需要回退时，先另存新版数据，卸载时保留配置。用原安装器恢复工作台和桌面 2.2.2、另外两个角色 2.2.0，再恢复升级前的工作区、用户目录、扩展包和插件数据，重开工作区。[发行验收](workbench-2.2.4-release.md)

## 从 2.2.1 升级

以下是 2.2.1 升至 2.2.2 的历史验收步骤。继续升级请参考[从 2.2.2 升级](#从-222-升级)。

1. 从托盘选择 **Quit**，确认 Loom 已退出。在安装目录外备份工作区、用户目录 `%LOCALAPPDATA%\PluginWorkbench-79f2e725` 和插件另存的数据。保留[原安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.1)与原扩展包。
2. 运行 2.2.2 安装器并选择原安装目录。核对工作台和 Ela 桌面为 2.2.2，日志和扩展管理器为 2.2.0。检查插件启用状态和草稿。工作台契约保持 9。
3. 若要让开始页跟随会话状态，请在扩展管理器中单独更新 [Loom AI UI 0.14.1](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.1) 并重启。[验收步骤](workbench-2.2.2-release.md#安装后手验)
4. 预装包损坏时，退出后重跑同一安装器。需要回退时，先另存新版数据，卸载时保留配置。用原安装器恢复工作台和桌面 2.2.1、另外两个角色 2.2.0，再恢复升级前的工作区、用户目录、扩展包和插件数据，重开工作区。[发行验收](workbench-2.2.2-release.md)

## 从 2.2.0 升级

以下保留 2.2.0 升至 2.2.1 的已验步骤。若按此路径继续升级，请先完成 2.2.1 的核对，再按[上一节](#从-221-升级)操作。

1. 从托盘选择 **Quit**，等所有 Loom 进程退出。在安装目录外备份工作区、用户目录 `%LOCALAPPDATA%\PluginWorkbench-79f2e725`、插件另存的数据和[原安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.0)。
2. 运行 2.2.1 安装器，选择原安装目录。工作台和 Ela 桌面更新至 2.2.1，运行日志和工作区扩展管理器仍为 2.2.0。工作台契约保持 9。重启后核对插件版本、实例启用状态和草稿。
3. 如果预装包损坏，退出后重跑 2.2.1 安装器。如需回退，先退出并另存新版数据，卸载时选择保留配置。用原安装器恢复 2.2.0 工作台和三个角色，恢复升级前的工作区、用户目录和插件数据，再重开工作区。[本次验收记录](workbench-2.2.1-release.md)

## 从 2.1.0 升级

**先核对原生扩展。** Loom 2.2 系列使用工作台契约 9。使用通用服务时，请同时准备 [Platform 0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) 和匹配的业务插件。使用 AI 时先核对[九个原生包的配套范围](ai-plugin-installation.md)。仍需使用契约 8 的扩展时，请保留 [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)。

1. 保存工作，从托盘选择 **Quit**，确认所有 Loom 进程已退出。
2. 在安装目录外备份工作区、用户目录 `%LOCALAPPDATA%\PluginWorkbench-79f2e725` 和插件另存的数据，保留原安装器与原扩展包。
3. 运行已核验的安装器。使用随附的桌面、日志和扩展管理器，先在空工作区确认启动。
4. 安装器不会替换可选服务。如已使用通用服务，请按[安装顺序](extensions.md#安装与工作区)将 0.1.0 升级至 0.2.0。装入为 2.2.0 重建的业务扩展，AI 插件和桥按[迁移说明](ai-plugin-installation.md#从-210-迁移与回退)分别核对。按提示重启后打开已有工作区，核对实例的版本和启用状态。

## 修复与回退

按原版本恢复配套包和备份。参见[从 2.2.2 升级](#从-222-升级)、[从 2.2.1 升级](#从-221-升级)和[从 2.2.0 升级](#从-220-升级)。

若预装包损坏，退出工作台后重跑同一份已核验的安装器。若本次从 2.1.0 升级并需回退，先退出并隔离升级后的工作区和用户数据，保留升级前的备份。卸载时选择保留配置。按[配套回退流程](runtime-recovery.md#检查顺序与终态)恢复 2.1.0 工作台、三角色及升级前的两份目录备份。若原先使用通用服务，确认恢复的是 0.1.0 包。AI 插件、能力桥及另存的历史和动作记录也须恢复到升级前的组合。

重新打开工作区前，在 2.1.0 安装目录用 PowerShell 只读检查恢复的工作区。将路径换成实际目录。

```powershell
.\workbench-inspect.exe --workspace "D:\Workspaces\Restored" --json
```

若检查失败或格式不兼容，请停止并核对备份，勿将升级后的数据直接交给旧版本写入。[2.2.0 发行验收](workbench-2.2-release.md)

## 安装与启动

运行安装器，选择简体中文或 English，然后选择目录与快捷方式。安装范围为当前用户，默认目录为 `%LOCALAPPDATA%\Programs\PluginWorkbench-79f2e725`。工作台、三个默认插件和运行库可以离线安装，无需 AI 套件。安装完成后从开始菜单打开 **Loom**。

## 打开工作区

首次启动会建立空白工作区。在工作台的扩展页面选择所需插件。配置与运行归档保存在工作区目录。已有工作区可以通过 `workbench.exe --workspace "D:\Workspaces\MyWorkspace"` 打开。

同一发行版沿用固定的安装身份，可以在工作台检查平台更新，也可以关闭工作台后手动运行正式安装器。下载时用发布页提供的 `.sha256` 核对安装包。升级和静默卸载保留使用数据。

## 卸载 Loom

在 Windows 设置中卸载 Loom 时可以取消，或选择以下一种方式。

- **卸载并保留配置** 会保留扩展安装、工作区和偏好。重新安装同一发行版时，已加装的扩展仍在，手动移除过的默认扩展仍保持移除。
- **卸载并删除配置** 会重置当前 Windows 用户下这个发行版的偏好、扩展安装记录、配套归属、版本历史、语言选择和系统包更新状态，并清除内置和已登记工作区的插件实例及启用状态。重装时只按新安装包清单提供默认扩展。可安全回收的制品会被清理，被占用的制品在下次启动时重试。

「未安装」中的线上推荐是桌面自带的目录，重装后仍可浏览，不代表已安装。直接删除程序目录不会触发配置清理。静默卸载和托管升级也保留用户配置。[安装记录的处理边界](adr/0018-reset-installations.md)

插件自行管理的设置和数据会保留，包括保存在 Loom 配置目录里的模型偏好、会话目录选择和历史记录。原始文件、导出副本、其他发行版的数据和外部凭据也会保留。若插件支持删除数据，请在卸载 Loom 前通过扩展页单独卸载该插件，并选择删除插件数据。

卸载器负责显示选项、核验安装身份和移除安装文件。选择删除配置后，工作台会在移除安装文件前核验配置归属并清理。清理失败会保留安装以便重试。[运行日志](runtime-logging.md)

## 从源码制作

准备 Windows x64、Visual Studio 2022 C++ 工具链、Qt 5.15.2 MSVC x64、CMake 3.21+、Ninja 及 Inno Setup 6.6 或更高的兼容版本。Qt 套件需包含 Qt Image Formats 提供的 `plugins/imageformats/qwebp.dll`。先按开发环境说明准备预编译插件与发布锁，再从暂存目录编译安装程序。可通过 `PLUGIN_RUNTIME_ISCC` 指定 `ISCC.exe` 的完整路径。 [默认插件装配](development.md#默认插件装配) · [Inno Setup 下载](https://jrsoftware.org/isdl.php)

```powershell
$env:PLUGIN_RUNTIME_QT5152_ROOT = 'C:\Qt\5.15.2\msvc2019_64'
$env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS = (Resolve-Path 'build/release-assets').Path
$env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK = Join-Path $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS 'release-lock.json'
.\tools\desktop.ps1 -Action package
```

安装器、同名的 `.sha256` 和 `platform-release.json` 位于 `build/ela-installer-msvc-release/dist/`。清单由实际安装资产计算，记录产品 ID、版本、目标平台、字节数和 SHA-256。正式发布时从候选目录取这三份文件。

### 从品牌资料制作安装包

运行 CMake 配置预设时使用 `-DPLUGIN_RUNTIME_BRAND_DIR=<品牌目录>`，各品牌使用各自的构建目录。该目录包含提供 `name`、`publisher` 和 `studio` 的 `brand.json`，以及 `app.ico`、`app-icon.png`、`mark-light.png`、`mark-dark.png`、`welcome.png` 和 `welcome-dark.png`。安装器使用同一套显示名称、发布者和图稿。快捷方式采用品牌显示名，下载文件名可使用 `installerName` 指定 ASCII 前缀。发行工具和在线更新均按实际发行清单识别资产。

`PLUGIN_RUNTIME_DISTRIBUTION_FILE` 选择具有 `windowsAppId`、`dataDirectory` 和可选 `githubOAuthClientId` 的配置，`PLUGIN_RUNTIME_RELEASE_SOURCE_FILE` 选择发行 UUID 与受信 GitHub 仓库。仅更换品牌时沿用两份配置。独立发行应分别分配 Windows AppId、安装和数据目录、发行 UUID 与更新来源。需独立显示 GitHub 授权品牌时，使用各发行版注册的 OAuth App 公共 Client ID。[发行身份设计](adr/0001-distribution-and-release.md)

## 正式候选验收

使用隔离的普通权限 Windows x64 交互式账户或虚拟机。准备干净的已提交源码、x64 MSVC 开发终端、CMake、CTest、Ninja、Qt 和正式插件发布锁。日志查询工具从选定的 Run Logs 标签使用同批 SDK 构建。脚本检查本机安装和产品数据，生成的测试数据归入证据目录。

首发直接验收安装。在 PowerShell 7 执行以下命令，将日志查询工具的路径替换为实际构建产物。

```powershell
$query = Read-Host 'plugin_runtime_log_query.exe 成品路径'
.\tools\test-platform-release-candidate.ps1 -ReleaseLock .\build\release-assets\release-lock.json -LogQuery $query
```

后续版本在命令中添加 `-PreviousInstaller <基线安装器路径>`。脚本分页读取正式 Release，按发行清单的媒体类型、发行 UUID、版本、安装资产大小和 SHA-256 确认最新基线。可通过 `GH_TOKEN` 或 `GITHUB_TOKEN` 为只读查询授权。远端基线无法确认时终止本次验收。

候选流程先用发布锁构建安装器、工作台和装配探针，并运行 CTest。默认目录用于验证全新安装。中文自选目录用于验证托管升级、工作区重开、日志查询和卸载。首发从相同源码另外构建 `1.0.1`，验证 `1.0.0` 到 `1.0.1` 的更新交接。后续版本使用同一发行的现有正式安装器验证实际升级。升级和卸载需核对工作区、插件、日志与用户文件。

在隔离的普通权限账户运行 `tools/test-windows-installer.ps1` 时，可加入 `-VerifyConfigurationRemoval`，额外检查取消、保留及明确删除配置。托管候选工作流在一次性普通账户的首次安装阶段启用此检查。使用自定义测试发行版时，通过 `-DistributionFile` 传入生成安装器时使用的发行身份文件。

选择删除配置时，工作台先核对已登记的工作区和配置目录。原有目录枚举无法区分空目录与列举失败，可能在遗留配置时报告成功。清理前逐层核对配置目录的类型、实际路径与列举结果。缺失的配置可以跳过，遇到路径重定向、目录被独占或无法完整枚举时中止并保留重试所需索引。释放占用并核实路径后可以重新卸载。删除平台配置不会移除插件保管的凭据、历史库或用户资料，需要清理插件数据时请先在扩展管理中选择删除该插件的本机数据。

所有必测项通过后，候选目录生成 `verification.json`。报表使用 v3，记录源码提交、安装资产摘要、安装模式、基线和测试结果。发布器在创建草稿前及公开前复核官方基线。发布参数 `-Path` 接收实际候选安装包和校验文件，`-ManifestPath` 接收发行清单，`-VerificationReport` 接收验收报告。[发布顺序](development.md#github-发布顺序)

### GitHub 托管候选

在 Actions 手动运行 **Windows platform release candidate**，选择 `main` 和本次候选提交，填写三个独立插件的已发布准确版本。对应 SDK 与插件均需发布为不可变 Release。工作流在一次性 Windows VM 中校验资产、构建目标 Run Logs 查询工具并运行验收。固定工具链为微软签名的 Build Tools 17.14.26，实际 x64 cl.exe 的完整版本必须与 SDK 相同。

隔离普通账户执行安装和卸载。工作流检查交互会话、用户 SID、工作台窗口和装配结果。缺少可用桌面时，应在具有相同工具链的隔离 Windows 桌面执行候选流程。

下载成功运行的 `verified-platform-candidate`，获取同批发行清单、安装器、校验文件、插件锁和 `verification.json`。`platform-candidate-evidence` 保存运行记录。首发演练制品只用于测试。公开发布使用原候选。[候选工作流](../.github/workflows/platform-release-candidate.yml)

## 公开分发

当前候选流程构建并验收未签名的 EXE。若接入 Authenticode 签名，应在实装验收前完成签名，并以签名后的同一份安装包生成校验文件与验收报告。平台许可和运行时声明位于安装目录的 `licenses`，第一方 MIT 文本为 `licenses/Loom-MIT.txt`。插件部件的许可范围由各包和对应仓库记录。 [Ela 资源来源](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/main/third_party/ela/UPSTREAM.md) · [平台第三方声明](../THIRD_PARTY_NOTICES.md)
