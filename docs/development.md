# 开发环境和构建

准备 CMake 3.21 或更高版本、Ninja 和 C/C++ 编译工具链。Core 使用 C++17。YAML 配置由独立的 `PluginRuntime::ConfigYaml` 提供，所需 LibYAML 源码随仓库提供。

## 预设

| 用途 | Debug | Release |
| --- | --- | --- |
| GCC Core | `core-gcc-debug` | `core-gcc-release` |
| Windows MSVC x64 Core | `core-msvc-debug` | `core-msvc-release` |
| Windows MSVC x64 Qt 基础层 | `qt-msvc-debug` | `qt-msvc-release` |
| Windows MSVC x64 工作台启动器和 SDK | `ela-msvc-debug` | `ela-msvc-release` |

每个预设拥有独立的 `build/<preset>` 目录。配置、构建和测试依次使用同一预设。

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug
ctest --preset core-gcc-debug
```

## Windows 桌面

桌面与语言扩展的装配及资源格式见[桌面与语言扩展](desktop-settings.md)。

安装 Visual Studio 2022 C++ x64 工具、Windows SDK、Ninja、CMake 和 Qt 5.15.2 的 MSVC x64 kit。普通 PowerShell 可调用包装脚本，脚本在独立进程加载开发环境。将 Qt 路径改为本机安装目录。

```powershell
$env:PLUGIN_RUNTIME_QT5152_ROOT = 'C:/Qt/5.15.2/msvc2019_64'
.\tools\desktop.ps1 -Action doctor -Preset ela-msvc-release
.\tools\desktop.ps1 -Action verify -Preset ela-msvc-release
.\tools\desktop.ps1 -Action run -Preset ela-msvc-release -Workspace (Join-Path $PWD 'build/workspace')
```

`-QtRoot` 可以显式指定 kit。`PLUGIN_RUNTIME_CMAKE_BIN` 可以指定 CMake 所在的 `bin` 目录。平台入口可通过 `-ModuleManifest` 指向独立构建且受信的 Qt 模块清单。命令行日志工具由运行日志插件仓库构建。 [运行日志](runtime-logging.md)

在已初始化的 x64 MSVC 终端中，也可以直接执行同一组 CMake 预设。测试前将匹配的 Qt DLL 加入当前进程的 `PATH`。

```powershell
$env:Path = "$(Join-Path $env:PLUGIN_RUNTIME_QT5152_ROOT 'bin');$env:Path"
cmake --preset ela-msvc-release -DPLUGIN_RUNTIME_INSTALL_SDK=ON
cmake --build --preset ela-msvc-release
ctest --preset ela-msvc-release
```

工作台、测试和 SDK 使用相同的 MSVC 工具链、动态 CRT 与 Qt 版本。需要独立插件工程时，先安装 SDK，再使用安装目录中的模板和 CMake package。[SDK 消费指南](sdk-consumer.md) · [验证矩阵](testing.md)

### 贴牌构建

`PLUGIN_RUNTIME_BRAND_DIR` 指向发行品牌目录。以 `app/shell/resources/loom` 为模板，替换名称、发行者、窗口图标、横标和安装向导图片。同一次构建的工作台和安装器读取同一品牌目录。用户可在应用数据目录下用 `branding/brand.json` 与同名 PNG 覆盖桌面展示。

同一发行调整品牌时沿用发行身份。并行发行时，使用 `PLUGIN_RUNTIME_DISTRIBUTION_FILE` 配置独立 AppId、数据目录与可选的公开 GitHub OAuth Client ID，并使用 `PLUGIN_RUNTIME_RELEASE_SOURCE_FILE` 配置独立的发行 UUID、GitHub 仓库地址与仓库 ID。[品牌资料](../app/shell/resources/README.md) · [发行身份](adr/0001-distribution-and-release.md)

### 默认插件装配

平台预设通过 `PLUGIN_RUNTIME_BUILD_WORKBENCH` 构建启动器和 Qt UI SDK。安装器装配接收 `.pluginpkg` 成品。默认插件的角色、模块身份、来源和附件名由装配配置提供，独立构建预设见各插件仓库。 [默认插件配置](../app/plugin_workbench/bundles/default-plugins.json) · [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela) · [运行日志](https://github.com/03PIE-Eve/Loom-Runtime-Logs) · [工作区扩展](https://github.com/03PIE-Eve/Loom-Workspace-Extensions)

需要随安装器首次分发普通扩展时，将其 `.pluginpkg` 放入预构建包目录，在 `default-extensions.json` 中记录附件文件名 `archive` 和 `sha256`。启动时通过用户扩展目录安装，保留已安装的版本，并根据目录中的发布记录记住用户已卸载的扩展。 [默认分发配置](../app/plugin_workbench/bundles/default-extensions.json)

简体中文语言包使用普通插件安装流程。 [简体中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN)

在平台仓库根目录将预编译包组装到开发运行目录。

```powershell
$bundleAssets = (Resolve-Path 'D:/build/plugin_runtime-default-plugin-assets').Path
$runtimeRoot = (Resolve-Path 'build/ela-msvc-release/bin').Path
cmake "-DBUNDLE_INPUT=$bundleAssets" "-DBUNDLE_DESTINATION=$runtimeRoot" -P cmake/StageDefaultPlugins.cmake
.\tools\desktop.ps1 -Action run -Preset ela-msvc-release -Workspace (Join-Path $PWD 'build/workspace')
```

正式安装包使用 `PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS` 指向已下载的三个 Release 附件，并使用 `PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK` 指向审核过的 v2 组装清单。清单为每个角色记录包名、版本和 SHA-256。组装阶段也会用平台自身的 Qt 模块预检核对 DLL 内嵌工具链，确保发布包与平台使用相同的 SDK、Qt 和 MSVC 编译器版本。失败时安装器构建会在调用 Inno Setup 前停止。

### GitHub 发布顺序

平台仓的 `Workbench SDK artifact` 工作流会随 `main` 的 SDK 相关变更运行。各插件仓的 `Release artifacts` 工作流读取指定的不可变 SDK Release，校验 ZIP 摘要，再独立执行本仓的构建预设。

SDK、原生插件和安装器使用同一个完整 MSVC 编译器版本。工具集目录名可能在编译器修补后保持一致。构建前可用 `cl /Bv` 核对 SDK 的 `PluginRuntimeConfig.cmake` 中记录的 `PluginRuntime_SDK_COMPILER_VERSION`。

1. 先独立构建平台 SDK，在开发终端用 `cmake --install build/ela-msvc-release --prefix <SDK目录>` 导出。将整个前缀打包到平台仓库的 `sdk-v<版本>` Release。SDK 发布与平台安装器发布使用不同标签，插件仓可以先拿到可用 SDK。
2. 在各插件仓用发布预设生成 `.pluginpkg` 和 `plugin-release.json`，两份文件一并上传到以插件版本命名的正式 Release，例如 `v2.2.0`。平台和官方预装插件仓启用不可变 Release。先上传全部附件，再发布草稿。 [GitHub Release 管理](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)
3. 在平台仓库下载指定插件版本。版本文件以角色为键，值为各插件独立版本，例如 `{"runtime-logs":"2.2.0","workspace-extensions":"2.2.0","desktop":"2.2.7"}`。脚本验证仓库 ID、Release 不可变状态、兼容性声明和附件摘要，再生成安装器需要的 `release-lock.json`。

```powershell
$output = Join-Path $PWD 'build/release-assets'
.\tools\prepare-default-plugins.ps1 -Versions .\release-versions.json -OutputDirectory $output -WorkbenchContract 9
```

4. 用发布锁构建并在隔离的普通 Windows 账户验收候选版。在 PowerShell 7 运行 `tools/publish-platform-release.ps1`，用 `-Path` 传入本次验收的安装器与同名 `.sha256` 文件、`-ManifestPath` 指定发行清单、`-VerificationReport` 指定本次的 `verification.json`，并传入已同步的提交和标签。发布器通过官方仓库的不可变 Release 确认产品基线，在草稿转正式前再次核对。`-ValidateOnly` 可离线校验候选资产及所提供的报告。SDK 使用 `sdk-v<版本>`，平台使用 `v<版本>`，发布说明取自该提交的 `CHANGELOG.md`。[正式候选验收](windows-installer.md#正式候选验收)

如果 SDK 或平台附件上传中断，再次运行发布命令会读取草稿的独立附件列表。已上传成功的附件须通过大小、媒体类型和 SHA-256 校验。确认上一次上传已停止后，用 `-RetryUploadId` 指定报错中的失败附件 ID，发布器重新读取草稿和附件状态后才替换该附件。系统代理中断请求时，可用 `-ApiNoProxy` 直连 GitHub API，或用 `-UploadNoProxy` 直连上传端点。

Loom 的正式发行清单以 `application/vnd.plugin-runtime.platform-release+json` 媒体类型上传，清单记录实际安装资产的大小和 SHA-256。安装包包含版本锁定的预装包。在正常启动确认前，独立插件更新进入当前安装的用户级试用目录。启动失败或上次试用未完成时，启动器使用已确认组合继续启动，必要时恢复安装器自带版本。

### 发布候选验收与草稿交接

[2.2.11](workbench-2.2.11-release.md)、[2.2.10](workbench-2.2.10-release.md)、[2.2.9](workbench-2.2.9-release.md)、[2.2.8](workbench-2.2.8-release.md) 和 [2.2.7](workbench-2.2.7-release.md) 的桌面与管理器使用 [Workbench SDK 2.2.7](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.7)。运行日志继续使用 2.2.0 版工具包。选择这三仓提交做源码联装时，一并勾选 `source-upgrade` 与 `released-role-sdk`，按[复验入口](plugin-management-validation.md#复验入口)固定三仓提交。

[2.2.6](workbench-2.2.6-release.md)、[2.2.5](workbench-2.2.5-release.md)、[2.2.4](workbench-2.2.4-release.md)、[2.2.2](workbench-2.2.2-release.md) 和[2.2.1](workbench-2.2.1-release.md)选用的预装角色包均由 Workbench SDK 2.2.0 构建。复现这些角色或 AI Contracts 3.2.0 时，按对应仓库要求使用 [2.2.0 开发包](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0)。安装时的契约检查和编译时的精确版本约束分别生效。

正式开发包单独运行工作流，留空插件提交。发布工作台前，在同一提交另用三仓的精确版本运行 `Workbench SDK artifact`。仅当三个工程都能用当前工作台 SDK 编译时，才直接传入提交而不选上述两个演练选项。该联装路径额外构建真实 Qt 镜像，检查同镜像 1,000 次启停和 64 个驻留槽的边界。装配测试在同一宿主、会话和后台实例上连续完成 100 轮日志交接、管理器退出与桌面恢复。反复启动 100 个独立进程无法验证跨轮次的资源释放。

本机能创建草稿但无法上传二进制附件时，可以在发布仓的 `main` 手动调用 `Stage release assets`。先按上面的发布规程校验候选并创建指向完整提交的草稿，再输入对应的 Actions 制品 ID 和草稿 ID。交接只接受当前主线手动构建成功的 SDK、插件包或已验证安装候选。校验制品摘要后仅补传缺失的正式附件，已有内容不一致时停止。GitHub 上传接口要求声明附件字节数。交接直接发送已核验的字节，避免从标准输入分块转发时丢失长度。

构建作业保持只读。四仓共用一个独立的草稿上传入口，避免给日常构建写权限或在每个仓库维护上传实现。该入口不删除附件、不移动标签、不公开版本。复核草稿及仓库不可变发行设置后，仍由发布者完成正式发布。

### 插件本机同步发布

官方插件可在自己的 Git 工作区配置同步入口。解压与目标工作台匹配且包含发布工具的正式 Workbench SDK Release。需要 PowerShell 7、CMake、Ninja 和有仓库写入权限的 GitHub 凭据。原生插件从 SDK 读取编译器元数据，并额外指定匹配的 Qt 和 Visual Studio。

```powershell
$sdk = 'D:/SDK/PluginRuntime'
$sync = Join-Path $sdk 'share/PluginRuntime/workbench/tools/sync-plugin-release.ps1'
& $sync -Setup -Branch 'main' -SdkRoot $sdk `
    -QtRoot 'E:/Qt/5.15.2/msvc2019_64' -VisualStudio 'C:/Program Files/Microsoft Visual Studio/2022/Professional'
git sync-release
```

语言包的配置命令省略 `-QtRoot` 和 `-VisualStudio`。发布前把即将发布的版本写入插件仓的 `CHANGELOG.md`，版本标题使用 `## 1.0.1` 这样的格式。提交后运行 `git sync-release`。同步入口按需递增补丁版本，构建并测试插件，在推送前对比源码和安装包中的版本条目。推送后，`plugin_runtime-publish` 钩子将该条目写入 GitHub Release，并校验发布附件。中途失败可在同一分支重跑。发布仓库使用插件声明的 `updateSource`，并启用不可变 Release。

## Windows 工作区冷启动与共享 UI

[隔离复现](https://github.com/03PIE-Eve/Loom/actions/runs/50521737591)中，首次联装和同进程重装都成功，退出后重新打开却有两个扩展被标为需要修复。启动器在桌面前恢复工作区。MSVC 为没有使用 UI 符号的宿主省去了 `plugin_runtime_ui.dll` 导入，桌面尚未装入时，扩展只能看到 Core 和 Qt。两种启动顺序必须使用同一套运行库。

工作台应在首次装配前从 UI 运行库读取它使用的 Core 身份，与宿主已有的 `coreRuntimeIdentity()` 比较。该私有调用为启动器建立直接导入，替代由桌面插件碰巧先加载共享库的依赖。保留原有工作区、管理器、桌面顺序，避免为尚未打开的工作区提前挂载桌面。继续限制外部 DLL 的搜索范围，不加入应用目录、当前目录或 PATH。共享库由系统加载器随进程持有，没有新增手动释放的句柄。公开 SDK、工作台契约 9 和插件包格式不变。

回归时在全新 Windows 进程、第一项扩展加载之前确认共享 UI 已经可用。再用独立测试工作区完成首次安装、退出重开、保留配置卸载、重装和单独移除失效引用。核对目录里的安装散列和工作区引用，独立检查操作结果及下次启动的状态。

### 工作区扩展的冷启动复验

Windows 上使用 AI Session 0.14.0、AI UI 0.14.2、Compaction 0.6.0 和 LLM 1.6.0 的已发布包，在一次性档案中验证。只装载本地包，不配置模型服务。修复前[首次安装及下次启动](https://github.com/03PIE-Eve/Loom/actions/runs/50522657592)可看到首装成功，重开时两项扩展依次返回 126。工作台本身仍能显示桌面，仅检查窗口出现或启动汇总中的错误数会漏报。

[修复后同包对照](https://github.com/03PIE-Eve/Loom/actions/runs/50522789440)包含首次联装、退出重开、保留引用卸载再联装、单独移除引用及卸载并清理当前工作区设置。验收时检查每个扩展的包摘要、缺失和待处理状态，并在另一个进程重新读取。不从测试代码主动导入 UI，不在系统目录复制 DLL。平台回归另用不依赖业务包的隔离进程，检查工作台启动前已映射安装目录中的共享 UI。

[跨版本对照](https://github.com/03PIE-Eve/Loom/actions/runs/50524180114)在同一工作区先后使用 Ela 2.2.2 和 2.2.3。旧加载顺序在两版桌面下均可复现错误 126。改为宿主在打开工作区之前引用共享 UI 运行库后，连续重开工作区时原包的摘要和实例数保持不变。覆盖 Session 0.14.0 搭配 AI UI 0.14.1、0.14.2 两种组合。

[2.2.4 联装与动画复验](https://github.com/03PIE-Eve/Loom/actions/runs/50528294794)使用同一版宿主与正式桌面包，在独立进程复核安装、重开、卸载、只移除引用和恢复。录屏使用本地活动提示和进度回执驱动实际控件，另在停止采集后测四种状态的重绘间隔。解码后检查像素，处理、等待、恢复、结束四段的标记出现与撤下时机正确。深色主题首次打开时，输入卡片内空白区域的灰度中位数由 147 降至 24（满量程 255）。参见[动效数据](start-page-v83-conversation.md#双绳标记与重绘间隔)。诊断程序不进入发行包。

## 用已发布的角色 SDK 做隔离演练

宿主 2.2.8 仍装配按 SDK 2.2.0 编译的运行日志和按 SDK 2.2.7 编译的桌面、管理器。三个仓库依赖精确的 CMake 版本。曾经只给日志指定工具包，宿主升级后，另外两仓在配置时就会拒绝新的宿主 SDK。改动角色仓的版本约束会偏离已发布输入，也无法验证实际组合。

单包复验与私有升级共用[角色 SDK 锁](../tools/extension-sdks.json)。在每轮独立目录下载、验摘要并解压。只在编译与测试各角色时切换 SDK 和搜索路径，随后恢复本轮宿主环境。私有升级再独立核对每个归档的公开头、工具链、契约及角色包声明，保留各角色实际使用的版本。默认同源联调仍要求全部角色使用当前构建，私有演练回执仅用于跨版本复验。调整角色锁时一并复核角色仓声明、不可变发行摘要及上述两条复验路径。
