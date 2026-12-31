# PluginRuntime 仓库外插件 SDK

Workbench SDK 2.2.12 包含 PluginRuntime SDK 1.0.0，适配工作台契约 9。SDK 和 Windows 工作台安装器分别发布。桌面作为系统模块提供页面、命令、通知和输出服务。业务 UI 扩展链接 `PluginRuntime::QtUiPluginSdk`，替换整个工作台界面的桌面扩展链接 `PluginRuntime::DesktopSdk`。安装包的产品版本与 `find_package` 使用的 SDK 版本分别演进。

## 重建既有扩展

**从 0.5.0 迁移的 Qt 插件需要重编。** 为支持[原位更新](#只调整追踪容量)，按值传递的 Context 增加了捕获修订。配套 SDK 的 CMake 助手自动生成 `toolchain.contextAbi = 2`。旧插件包因契约不符被拒绝。直接加载旧 DLL 时还会检查 SDK 与上下文布局。更新宿主时同步重建并替换整套 Qt 插件，回退时恢复原来的整套制品。已发布的 2.1.0 仍使用原有配套包。

用 `find_package(PluginRuntime 1.0.0 EXACT CONFIG REQUIRED COMPONENTS QtUiPluginSdk)` 引用新版 SDK，通过 `plugin_runtime_add_qt_ui_plugin` 生成 Qt metadata 和工厂 IID。C++ 头文件使用 `<plugin_runtime/...>`，命名空间使用 `plugin_runtime::`。对于 Native 模块，使用 `<plugin_runtime_abi/...>` 的声明重建并导出 `plugin_runtime_module_query_v1`、`plugin_runtime_query_v1` 和所实现的可选接口。构建助手生成与产物匹配的清单、SHA-256 和 `.pluginpkg`。第三方作者可沿用既有模块和插件 ID，已有工作区按这些 ID 关联实例。

当前交付面向 Windows x64、匹配 MSVC、动态 CRT 与 Qt 5.15.2 的共享 C++ 插件。安装模板的 CMakeLists 指定生产该 SDK 的精确版本。插件和实际宿主使用兼容的同一组 Core/Qt/Ui 共享库，Qt 加载器检查实际 Core 身份和 metadata。

第一方代码采用 [MIT 许可证](../LICENSE)。随源码使用的第三方依赖及其来源见[第三方声明](../THIRD_PARTY_NOTICES.md)。

## 使用已发布的 SDK

已锁定 `WorkbenchHost 2.2.7 EXACT` 的桌面与扩展管理器继续使用 [2.2.7 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.7)。已锁定 `WorkbenchHost 2.2.0 EXACT` 的角色工程请继续使用 [2.2.0 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0)。为 Loom 2.1.0 开发时继续使用 [2.1.0 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.1.0)，对应 PluginRuntime 0.5.0 和工作台契约 8。下文使用 1.0.0 的接口。

下载 [Windows x64 SDK 2.2.12](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.12/Workbench-SDK-2.2.12-windows-x64.zip)，对照[发行说明](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12)核对版本并完整解压。在 x64 MSVC 开发终端设置 `PLUGIN_RUNTIME_QT5152_ROOT` 指向 Qt 5.15.2 的 MSVC x64 目录。编译器完整版本见解压目录中的 `lib/cmake/PluginRuntime/PluginRuntimeConfig.cmake`，工具集目录版本见 `sdk-build.json`。

复制 `share/PluginRuntime/templates/qt-ui-plugin` 到空目录，进入该目录，按模板 README 构建 `external_page_package`。在使用契约 9 的配套工作台扩展页面安装生成的 `build/external_page.pluginpkg`。这个流程仅需解压后的 SDK 和开发工具链。

调用通用服务的插件另需 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0)。将解压后的前缀加入 `CMAKE_PREFIX_PATH`，用 `find_package(LoomPlatformContracts 1.2.0 EXACT CONFIG REQUIRED)` 导入，插件目标链接 `Loom::Contracts`。运行时按需安装[契约 9 的 0.2.x 服务包](https://github.com/03PIE-Eve/Loom-Platform/releases)。

## 空闲换版的接入条件

工作台 2.2.8 支持已加载的原生服务在同一进程内换版。旧包和新包均须声明 `replaceWhenIdle`。宿主核对版本顺序、模块与插件身份、来源、兼容性、配套声明、安装记录和实际影响范围。已加载的 `restartOnly` 或 `recreate` 版本首次迁移仍需重开工作台。仅重建实例无法证明 DLL 已切换。

- 在插件根工厂声明依赖与必需输出。消费者可用独立的动态子实例同时订阅多个端口。所有实际借用都须来自对应的托管依赖。换版先等待调用结束与旧激活清理完成，再由原父实例下的连接重新获取服务。
- 工具连接可同时依赖独立授权和目标服务，并向可重绑的末端消费者发布必需输出。等待授权、尚无输出或下游的连接可以继续等待。未声明的租约、额外子树、配置绑定和有状态的业务连接须走完整重建流程。
- 根服务可自行创建只观察一个外部端口的无状态子实例。父实例必须唯一。新工厂按相同的服务键、类型、版本要求、能力与作用域重新创建它。观察者直到提交完成且解除冻结后才可获得服务。禁止将旧 DLL 的对象或回调带到新代。
- 服务自身需要迁移数据时，通过现有状态接口声明模式，导出有界的值并校验后恢复。保留旧代可恢复的数据，覆盖导入失败与新版本激活失败。状态交接不提供跨进程持久化。

发布或恢复后，请重新获取服务引用，并通过实际调用核实可用性。旧引用和依赖旧代的业务授权不应继续使用。请分别测试正常切换、激活失败后的恢复、取消等待和重开工作区。

## 从源码生成 SDK

在 x64 MSVC 开发终端中设置 `PLUGIN_RUNTIME_QT5152_ROOT` 指向匹配 Qt kit。下面使用 Release 预设。

```powershell
cmake --preset ela-msvc-release -DPLUGIN_RUNTIME_INSTALL_SDK=ON
cmake --build --preset ela-msvc-release
$sdkPrefix = Join-Path $PWD 'build/sdk-install'
cmake --install build/ela-msvc-release --prefix $sdkPrefix
```

安装前缀可整体搬迁。消费者自行提供匹配的 Qt 开发套件。运行宿主时需要匹配的共享运行库。默认 Ela 桌面的控件库随其独立模块交付。

## 先运行不依赖 Qt 的组合示例

SDK 1.0.0 提供[编辑器示例](../examples/runtime/composition_demo.cpp)和[追踪容量示例](../examples/runtime/trace_config_demo.cpp)。前者在一个进程中挂载真实 Kernel、编辑器、必需的存储和可选的导出服务。测试驱动负责推进时间和队列。插件激活函数只使用公开的 Context 和服务引用。

**选择安装树。** 使用完整的 2.2.12 SDK 安装目录或 ZIP。发行版 2.1.0 的旧 ZIP 不含这些新增接口。复测时记录构建提交与 ZIP 的 SHA-256。下载 ZIP 后，先用 `Get-FileHash -Algorithm SHA256 -LiteralPath $zip` 对照该次构建记录，再解压到空目录。若从源代码生成，记录 `git rev-parse HEAD` 和构建预设。

**在仓库外运行。** 准备 CMake 3.21 以上、Ninja 和 MSVC x64 开发终端，使用动态 CRT。用 `cl /Bv` 核对编译器版本与 `lib/cmake/PluginRuntime/PluginRuntimeConfig.cmake` 中的 `PluginRuntime_SDK_COMPILER_VERSION`。相同工具集目录下的编译器补丁版本仍可能不同。以下 PowerShell 命令从含 `sdk-build.json` 的解压根目录或 Release 安装前缀根目录执行。独立工程通过精确版本导入 Core 和 Testing，构建后把配套 Core DLL 复制到示例旁。

```powershell
$prefix = (Resolve-Path .).Path
$demo = Join-Path $env:TEMP ("loom-demo-" + [guid]::NewGuid().ToString("N"))
cmake -S "$prefix/share/PluginRuntime/examples/runtime" -B $demo -G Ninja '-DCMAKE_BUILD_TYPE=Release' "-DPluginRuntime_DIR=$prefix/lib/cmake/PluginRuntime" '-DCMAKE_DISABLE_FIND_PACKAGE_Qt5=ON'
if ($LASTEXITCODE -ne 0) { throw '示例配置失败' }
cmake --build $demo
if ($LASTEXITCODE -ne 0) { throw '示例构建失败' }
foreach ($exe in 'composition_demo.exe', 'trace_config_demo.exe') {
    if (-not (Test-Path -LiteralPath "$demo/$exe" -PathType Leaf)) { throw "缺少示例程序 $exe" }
    & "$demo/$exe"
    if ($LASTEXITCODE -ne 0) { throw "$exe 退出码为 $LASTEXITCODE" }
}
```

看到 `Editor epoch 1: exporter off/on/off/on, draft preserved` 后进程以零退出。编号取自该次运行。示例先检查草稿，再发布、撤回并替换导出服务，每步核对编辑器代次。最后停止编辑器，刻意延迟保存回执，确认停止会等待保存完成，再撤回服务并核对资源。这个例子在 Kernel 内挂载插件。要生成工作台可安装的包，使用下文的 Qt UI 模板。

Workbench SDK 2.2.12 的 ZIP 和源码安装树均包含[工作区就绪](../examples/runtime/readiness_demo.cpp)和[子树调用策略](../examples/runtime/call_policy_demo.cpp)示例。构建后另运行 `readiness_demo.exe` 和 `call_policy_demo.exe`。这两个示例均使用现有 SDK 接口，已发布的 2.2.0 ZIP 未附带这两个源文件。

### 只调整追踪容量

第二个程序输出 `Trace epoch 1: 512 -> 4 -> 8, retained 9..12, listener closed`。它从第一次发布起一直使用同一个服务引用。写入 1–12 后，容量从 512 缩到 4，只剩 9–12。扩到 8 时已淘汰的记录不会重新出现。尝试 0、513、小数或一次同时改动容量和模式，示例会核对请求被拒绝、运行修订和记录均不变。再写入 13，只增加一条。继续写入到 18，缓冲只保留 11–18。停止实例后监听数归零。

这个[追踪缓冲](../examples/runtime/trace_buffer.hpp)只接受示例约定的规范文本。必填的 `maxRecords` 是 1–512 的整数，可选的 `mode` 取 `full` 或 `brief`。独立调用时按 `{"maxRecords":4,"mode":"brief"}` 的顺序和格式传入。工作区配置则由 Loader 解析 YAML 并规范化。

1. 在激活时解析 `ctx.config()`。用 `ctx.bindConfig<History>` 登记初始值和本代唯一的准备函数。准备函数接收旧值、原配置和候选配置。它先校验完整输入，再复制历史并在副本上裁剪。失败时直接返回错误。不要修改在线对象、发起 I/O、等待任务或登记新资源。
2. 用 `ConfigCell<History>` 连接服务与订阅。每次业务调用在 owner 线程调用一次 `read()`，检查非空并在该次调用内保留所得指针。提交后新调用取得新值，旧调用仍持有原值。过期、冻结或线程不符时读取会返回空指针。旧 `Context::config()` 和通过该上下文登记的清理快照保留捕获时的配置。要同时读取当前生效值和修订，使用 `ctx.runningConfig()`。
3. 独立宿主只在已激活实例上调用 `instance.updateInPlace(R"({"maxRecords":4})", expectedRevision)`。期望修订取自该实例的快照。成功后核对操作回执中的新修订和原代次。请求过期时先重读快照再决定是否继续。普通 `update` 仍会换代。

工作区管理的实例由配置会话驱动。宿主把 `maxRecords` 列入定义目录的 `inPlaceFields`，在接受目标前使用同一验证函数。仅容量变化时可原位应用。同时变动模式时整份配置走换代，身份、域或依赖变化则重建。目标已接受但准备失败时，查看运行回执中的错误，旧值保持生效。保存冲突时磁盘仍是原内容，重新确认磁盘基线后再保存。重开工作区使用磁盘上的值。示例中的容量字段只用于受控试点。

### 从示例改成自己的插件

1. 生产目标链接 `PluginRuntime::Core`，引入 `<plugin_runtime/composition.hpp>`。只有测试目标需要 `PluginRuntime::Testing` 和 `<plugin_runtime/testing/fixture.hpp>`。
2. 把插件离不开的服务写成 `ServiceInput<T>`，按参数顺序交给 `definePlugin`。例如示例的存储是强依赖。回调只在输入齐备时收到本代 `Context` 与 `ServiceRef<T>`。使用 `withService` 访问服务，借用的对象不出回调。声明输出后在激活内通过 `provide` 暂存，激活成功才对其他消费者可见。
3. 单个同步增强使用 `observeService<T>`。先检查返回值，失败时把错误交给调用者。成功表示已创建子实例，保留它以便查询、重试或提前停止。服务起初缺席时不会触发首次通知，增强应默认关闭。服务出现时保存新引用，收到 `std::nullopt` 时撤下旧绑定。附着可能中途失败，撤销逻辑应能处理部分初始化。
4. 多项输入或异步撤销使用 `whenServices`，传入父 Context、返回 `Task<void>` 的激活函数和各项输入。用子 Context 登记撤销，将覆盖全部在途工作的任务返回给清理回调。例如示例中 `ctx.onCleanup` 等待的保存任务属于编辑器，若改成导出专用任务，登记到导出子实例即可。避免在回调里等待自己的停止。
5. 用定义目录验证配置。按[追踪容量示例](#只调整追踪容量)限定可原位更新的字段。其余配置沿用普通更新，等待操作目标结算，换代后重新取得服务引用。
6. 提供自定义长期订阅时，用 `<plugin_runtime/registration.hpp>` 的 `registerOwned` 将撤销绑定到调用者，进入回调前核对注册号和准入谓词。需要延时工作时用 `<plugin_runtime/scoped_timer.hpp>` 的 `ScopedTimer::after` 或 `interval`，由实际使用方持有作用域。提前停用时请求 `close()`，核对清理回执。

### 定位增强没有生效的原因

| 现象 | 检查和处理 |
| --- | --- |
| CMake 找不到 Testing，或缺少组合头 | 确认所选前缀含 `include/plugin_runtime/composition.hpp`。核对本次安装目录、编译器完整版本和 Release 配置，换空构建目录重新配置。 |
| 编辑器可用，增强在 Pending | 查子实例 `dependencies()` 的键、域和版本。依赖的 `error` 有值且 `phase` 为 `service.missing` 时，发布匹配服务后会自动重新求解。 |
| 增强在 Failed | 查子实例 `snapshot().value().failure` 的错误和原因链。若依赖报告 `service.type`、`service.minor` 或 `service.capability`，先纠正类型、次版本或能力，再对已静止的子实例调用 `retry()`。检查返回值，等待本次操作的 `target`，核对 `outcome` 为 `StableOutcome::Active`。首次激活失败后，`ready()` 会一直保留该次失败。 |
| 停用后仍有工作 | 检查 `stop()` 的结果、`quiescent` 与错误列表。测试中检查 `finish()` 报告的实例、租约、effect 和计时器。释放真实阻塞源后再核对，不能以队列为空推断安全卸载。 |

## 外部消费

页面模板用 `find_package` 的 `EXACT` 模式加载生产者版本并调用 `plugin_runtime_add_qt_ui_plugin`。安装包导出 `PluginRuntime::Core`、`PluginRuntime::Qt`、`PluginRuntime::Ui`、`PluginRuntime::QtPluginSdk` 和 `PluginRuntime::QtUiPluginSdk`，常规 UI 插件链接最后一个目标。安装树保留完整的 SDK 头目录以兼容已有消费者。可见的 Loader、ModuleHost 和 Replacement 宿主声明由宿主装配使用，插件的受支持链接接口以导出目标为准。

只使用运行时的工程可以请求 `Core` 组件。后台 Qt 插件请求 `QtPluginSdk`，用 `plugin_runtime_add_qt_plugin` 构建，用 `plugin_runtime_add_extension_package` 打包并在 `package.json` 中声明 `"kind": "service"`。此构建只查找 Qt Core。

日常开发可以直接加载模板生成的 `module.json`。将 `$moduleManifest` 设置为生成文件的绝对路径，再从平台仓库运行。

```powershell
.\tools\desktop.ps1 -Action run -Preset ela-msvc-release -Workspace (Join-Path $PWD 'build/sdk-workspace') -ModuleManifest $moduleManifest
```

helper 接口为：

```cmake
plugin_runtime_add_qt_ui_plugin(my_plugin
    SOURCE plugin.cpp
    MODULE_ID org.example.my-plugin
    PLUGIN_ID example.my-plugin
    MODULE_VERSION 1.0.0
    SOURCES implementation.cpp contract.hpp)
```

`SOURCE` 包含 QObject 工厂、`Q_PLUGIN_METADATA` 和 `<source-stem>.moc`。修改模板的 `PLUGIN_ID` 即可同步生成工厂使用的目标私有字符串宏 `PLUGIN_RUNTIME_QT_UI_PLUGIN_ID`、Qt metadata 与模块清单。两个 ID 都以 ASCII 字母开头，点分段至少一个字符，段内可使用 ASCII 字母、数字、下划线和连字符，最长 128 个字符。metadata 文件名为 `plugin_runtime_plugin_metadata.json`。助手用 SDK 版本填入工具链记录，链接完成后按实际 DLL 生成 `module.json`。输出位于本目标独立的 `module/<target>` 目录，加载器为 `qt-ui`，驻留策略为 `resident`。

## 契约与资源

### 制作离线扩展包

在调用 `plugin_runtime_add_qt_ui_plugin` 后加入以下构建声明。`README` 指定详情介绍，`CHANGELOG` 指定版本变更记录，`ICON` 指定 PNG 图标，三项均可省略。

```cmake
plugin_runtime_add_extension_package(my_plugin PACKAGE_JSON package.json README README.md CHANGELOG CHANGELOG.md)
```

两份文档均使用 UTF-8 编码，每份最多 256 KiB，打包后位于包根目录的 `README.md` 或 `CHANGELOG.md`。工作台在确认安装前即可展示文档，安装后仍可离线阅读。修改已发布版本的说明文档时也需要递增版本号。

`README.md` 用于产品介绍。介绍可先写用途，再列出功能和使用入口。提供多种语言时，在文件第一行使用 `<!-- plugin_runtime:readme-locales -->`，每段独立介绍以 `<!-- plugin_runtime:locale en -->`、`<!-- plugin_runtime:locale zh-cn -->` 等标记起始，首段为没有匹配语言时的默认介绍。详情在有多段可读介绍时提供选择器。仓库的构建与贡献说明可以留在独立的开发文档里。

发布前在 `CHANGELOG.md` 增加例如 `## 0.3.4` 的版本标题和正文。插件的同步发布入口会核对成品包，再把这个版本的正文用于 GitHub Release。内置服务可通过最新 SDK 中 `plugin_runtime_add_bundled_service` 的 `README` 和 `CHANGELOG` 参数传入这两份文档。

原生扩展需要使用匹配 SDK 重新编译并采用格式 2。无论是否传入 `RELEASE`，`plugin_runtime_add_extension_package` 都将构建时的版本与契约写入包描述的 `workbench`。工作台拒绝缺少契约或契约不匹配的原生包。语言资源继续使用独立格式 1。发布前可用目标工作台打开成品，预览名称、正文和变更记录并检查编码。

下面是业务扩展的 `package.json`。模块 ID、插件 ID、模块版本和 DLL 的 SHA-256 都取自生成的 `module.json`。展示名称与发布者由作者填写，单行摘要 `description` 和默认实例配置 `defaultConfig` 可以省略。

```json
{
  "formatVersion": 2,
  "kind": "business",
  "name": "项目面板",
  "publisher": "示例团队",
  "categories": ["工作区"],
  "description": "为当前工作区提供项目面板。",
  "defaultConfig": {}
}
```

可选字段 `categories` 最多允许 32 个分类，每项最多 64 个字符。同名分类忽略大小写、保留首次出现的名称与顺序。`homepage` 使用网页 URL，`repository` 和 `bugs` 可以使用 URL 字符串或含 `url` 属性的对象。所有资源链接都须是无登录凭据的 HTTP 或 HTTPS 地址。`license` 可填写简短的许可证标识、SPDX 表达式或许可证网页地址。这些字段和 README 一起参与发布内容校验。

在线更新使用 `updateSource`，其中 `repository` 是公开 GitHub 仓库的主页，`repositoryId` 是 GitHub API 返回的仓库数字 ID。用户确认安装时保存该来源。将 `.pluginpkg` 上传为正式 GitHub Release 附件，Release 标签使用 `v1.2.3` 或 `1.2.3`，版本与包内声明一致。工作台会核对仓库、附件 SHA-256、版本和模块身份。

工作区扩展可在包描述中声明一层 `companions`，最多 32 项。每项使用独立扩展的模块标识和更新来源，兼容版本区间包含 `minVersion`，不含 `maxVersion`。可选项默认勾选。配套关系只影响本次安装，每个包仍独立发布。导入本地包时，将配套包放在同一文件夹。在线安装时，每个配套仓库需提供不可变的正式 Release 与 `plugin-release.json`。

```json
{
  "companions": [
    {
      "moduleId": "org.example.viewer",
      "repository": "https://github.com/example/viewer",
      "repositoryId": 123456,
      "minVersion": "1.0.0",
      "maxVersion": "2.0.0",
      "optional": false
    }
  ]
}
```

执行 `cmake --build build --target my_plugin_package`。将 `build/my_plugin.pluginpkg` 交给用户，在首页选择安装包，检查详情并确认安装。业务实例由工作区配置保存。更新时递增 CMake 的 `MODULE_VERSION`。平台会检查映像摘要和本机工具链兼容性。

### 开发桌面布局扩展

复制安装前缀中的 `share/PluginRuntime/templates/desktop`。模板使用 `find_package(PluginRuntime ... COMPONENTS DesktopSdk)`，链接 `PluginRuntime::DesktopSdk`，并在 `package.json` 中指定 `"kind": "desktop-layout"`。模板中的 `QMainWindow`、工具栏和顶级布局由布局扩展创建。工作区为其中一个拥有空布局的子控件。

布局实例通过 `Context` 取得 `plugin_runtime::desktop::LayoutServiceV1`，在应用线程调用 `attach` 将顶层窗口交给当前桌面。窗口交付时须保持隐藏、没有父对象并关闭 `WA_DeleteOnClose`。桌面将当前工作区嵌入指定位置，负责窗口和原有服务。自定义导航可用 `invoke` 调用桌面动作。

构建 `external_desktop_package` 并安装生成的扩展包，再为当前工作区创建布局扩展实例。

### 开发完整桌面

完整桌面使用匹配的 `WorkbenchHost` SDK，在 `package.json` 中声明 `"kind": "desktop"`，随包携带构建所用的工作台契约号。SDK 的 `desktop_contract.hpp` 声明 `DesktopBootstrap` 和 `DesktopView`。桌面通过启动结构读取工作区名称，以实例资源持有窗口，向 `DesktopBootstrap::window` 交付弱引用，并在同一激活代发布页面、命令、输出和通知服务。桌面可以额外发布 `LayoutServiceV1` 或 `StatusBarServiceV1`。

在扩展详情中选定完整桌面，下一次启动验证新桌面的窗口和服务。可用 `workbench --safe-desktop` 单次进入默认桌面。

### 为安装器提供插件包

预装插件使用匹配的 `WorkbenchHost` SDK，在自己的仓库构建和测试。`WorkbenchHost::HostWorkspace` 与 `WorkbenchHost::HostCatalog` 供独立集成测试模拟宿主使用。插件 DLL 通过注入的接口使用宿主服务，避免把这两个实现链接到 DLL。平台安装器接收 `.pluginpkg` 和发布锁。独立插件的 `plugin-release.json` 描述包版本、目标平台、工作台契约与附件摘要。所有插件共用的本地官方发布工具安装在 `share/PluginRuntime/workbench/tools`。 [默认插件装配和发布](https://github.com/03PIE-Eve/Loom/blob/main/docs/development.md#默认插件装配) · [Ela 桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela) · [运行日志](https://github.com/03PIE-Eve/Loom-Runtime-Logs) · [工作区扩展](https://github.com/03PIE-Eve/Loom-Workspace-Extensions)

### 三仓源码联调

发布 SDK 之前，可以在平台仓库手动运行 `Workbench SDK artifact` 工作流。在 `plugin-commits` 填入键为 `runtime-logs`、`workspace-extensions` 和 `desktop` 的 JSON 对象，值分别使用三个仓库已审阅的完整小写提交哈希。留空时仅构建和验证独立 SDK。

指定提交后，Windows 作业从本次安装的 SDK 构建三项预装插件，运行各仓测试，装配只有三个预装角色的运行目录，并执行平台验收与外部 SDK 消费者测试。`source-integration-evidence` 包含各仓 JUnit 报告和制品摘要。此流程无需 AI 仓库、预发布标签或已上传的插件包。正式候选安装器仍需独立验证不可变发行、发布锁和安装升级路径。

### 业务插件

ModuleManager 是唯一动态模块入口。loader root 只做 factory，交给 QPluginLoader 管理；每次 `create` 返回新建、无 parent、处于应用线程的业务 QObject。业务对象的页面、服务、连接、任务与线程必须登记到本代 context，并在 cleanup 屏障内完成释放。不得手动删除 root、绕过失活代身份、保存服务借用中的裸引用或用未托管回调继续访问插件。页面通过 `ui.pages` 服务贡献，宿主内部窗口不成为 SDK 接口。

支持彻底卸载的 Qt 工厂在 `Q_INTERFACES` 声明可选的 `IQtPluginDataUninstallV1`，并向 `plugin_runtime_add_qt_ui_plugin` 传入 `DATA_UNINSTALL`，让宿主在载入前显示清理选项。宿主验证已安装的包及工厂身份，等待业务实例完整停止，然后在应用线程调用 `deleteLocalData`。回调收到插件 ID 及只读的工作区实例 JSON 配置，须同步完成并支持重试。只删除能验证归属的插件数据，保留工作区文档、显式导出的文件和其他插件的存储。数据仍被占用或无法确认归属时返回错误。普通卸载保留插件数据。

Windows 本地数据路径由 `<plugin_runtime/module/qt_local_data_files.hpp>` 的 `module::local_data::nativeFilePath` 统一转换。插件保留原来的规范路径用于配置和身份比较，调用支持扩展路径的存储引擎时再转换。即使主文件仍在普通路径长度内，事务附属文件也可能超限。只在删除时或只在写入时转换会让两条路径访问不同的文件集合。

清理时用 `DirectoryPins` 持有祖先目录，通过 `openFile` 核对文件类型和共享状态。插件核验数据归属后用 `requestDisposition` 删除已经核验的文件。路径转换本身不授予访问权。此改动位于 SDK 头文件，业务包需以新版 SDK 重新构建才能获得修复。

Workbench SDK 2.2.0 可在工厂根对象上实现 `module::IQtServicePluginV1`，并将接口列入 `Q_INTERFACES`。工厂的 `services(pluginId)` 在创建实例之前返回 `module::QtServices`。每个插件的强依赖和输出各限 128 项，同一代只协商一次。常规工作区业务包和服务包可以声明类型化服务，桌面、布局和预装角色使用宿主固定契约。开发时使用同一修订构建 SDK 和宿主，2.0.0 发布制品没有这个新增接口。

[三个独立包的源码](https://github.com/03PIE-Eve/Loom/tree/main/tests/host/live) 展示了可选增强的写法。文档和提供者各自发布服务，只有增强包在依赖列表中声明两者。提供者退出会撤销增强能力，文档可以保留草稿并继续导出。服务接口定义应放在双方共享的契约头中，异步工作通过 `ServiceRef::invoke` 持有租约直到任务真正完成。

配套宿主在工作区首次协调前发布 `qt.scheduler` 和 `workspace.origin`。需要按安装身份区分调用方的服务可包含 `<plugin_runtime/module/origin.hpp>`，声明 `ServiceRequirement::of<module::OriginLookup>({module::workspaceOriginService})`，通过 `Context::consume` 取得引用，在 `withService` 内把调用方的有效 `Context` 传给查询函数。开发清单、内置实例、未发布候选或已退役实例查不到来源。持久记录按 `moduleId` 和 `pluginId` 共同区分，运行定义与模块代次仅用于本进程核对。此接口不判断发布者可信度，2.0.0 发布制品未提供。

每份原生业务包声明一个驻留 Qt 插件，同一工作区可以启用多个包的实例。桌面提供 `ui.pages`、`ui.commands` 和 `ui.output`，宿主提供 `qt.scheduler`。后台任务如需在桌面退出后持续运行，将界面能力交给独立的消费者实例。即使在运行时才成功调用一次 `Context::consume`，提供者退役时也会导致该消费者换代。

通过 `<plugin_runtime/ui/status_bar.hpp>` 使用可选的 `ui.statusBar/v1` 服务。用激活代的 Context 消费服务并登记状态项。状态项支持文字、提示、语义图标、左右对齐、优先级以及同代的命令 ID。可以保存句柄并随业务状态调用 `update()`，或提前调用 `close()`。未提供该服务的桌面返回 `DependencyMissing`。安装 SDK 的 Qt UI 模板演示了可选登记。

`plugin_runtime_ui.dll` 提供业务插件调用的通用服务接口。默认桌面实现及其 `ElaShell` 声明由 Ela 桌面仓库维护。宿主装配通过 Workbench SDK 的桌面与贡献后端契约连接具体实现。 [Ela 桌面仓库](https://github.com/03PIE-Eve/Loom-Desktop-Ela)

配置、持久业务数据与热替换状态是三个独立契约；运行态快照不自动变成跨进程持久化。数据版本、插件版本、SDK/ABI、应用版本分别记录。Qt 插件只驻留；C ABI Native 物理卸载必须对准确新产物做独立资格、审查及明确采用。SDK、manifest、构建成功或模板不会扩大批准名单。

## 分层诊断

- 找不到 PluginRuntime：检查安装完整性、`PluginRuntime_DIR` 或 `CMAKE_PREFIX_PATH`；不要把仓库 build 路径伪装成安装前缀。
- 平台、编译器、CRT、配置不匹配：使用与 producer 完全匹配的 x64 MSVC /MD（Debug 为 /MDd）和单配置 Debug/Release；SDK 配置会给出实际不匹配原因，不自动回退到另一配置。
- 找不到 Qt。提供完整的 Qt 5.15.2 开发安装和 SDK 前缀，保证 CMake 能找到开发头与导入库。
- metadata/manifest 或 Core 身份被拒：检查 plugin ID、模块版本、实际工具链以及宿主/插件是否使用同一共享库；不要修改宿主预检或填假摘要。
- 依赖等待、实例失败、清理保留或业务保存错误：检查宿主 Module/Session 原诊断与插件业务数据契约。不要将配置成功等同于装载成功，或把业务错误改为新的 SDK 批准来源。

启用 `PLUGIN_RUNTIME_INSTALL_SDK` 后，`ctest --preset ela-msvc-release -L sdk` 从阶段安装目录取得模板，在独立目录构建。回归用例 `sdk.installed_qt_consumer` 覆盖业务页面、桌面打包、真实外部窗口的启动与退出、恢复 Ela 和不兼容桌面的拒绝。

## 插件本地化

业务插件与外部桌面插件可在 `package.json` 中声明自己的文案。将 UTF-8 JSON 文件与清单放在同一级，由 `WriteExtensionPackage.cmake` 随包交付。下面是清单中的可选字段。

```json
{
  "localizations": {
    "en": "l10n.en.json",
    "zh-cn": "l10n.zh-cn.json"
  }
}
```

声明该字段时必须包含 `en`。每份文件都是消息 ID 到文案的 JSON 对象，例如 `{"page.title":"My Page"}`。译文使用英文文件中已声明的消息 ID 和同样的格式参数。插件也可以由独立语言包按 `module.json` 中的模块 ID 提供译文。桌面优先用所选语言包的有效译文，其次是插件自带的对应语言，再回退到插件英文。

插件激活时可从 `Context` 消费 `<plugin_runtime/ui/localization.hpp>` 定义的服务。使用模块 ID 读取本次运行的快照，可以将结果保留在插件实例中。

```cpp
const auto localized = context.consume<plugin_runtime::ui::LocalizationService>({plugin_runtime::ui::localizationService});
if (!localized.hasValue()) return plugin_runtime::failedTask(localized.error());
plugin_runtime::ui::Localization messages;
const auto read = localized.value().withService([&] (const plugin_runtime::ui::LocalizationService& service) {
    messages = service.forModule(QStringLiteral("org.example.my-plugin"));
});
if (!read.hasValue()) return plugin_runtime::failedTask(read.error());
const auto pageTitle = messages.text(QStringLiteral("page.title"));
```

随附的工作区扩展插件负责发布此服务。插件若也支持其他嵌入宿主，可为服务不可用的场景提供自己的默认值。语言选择和同一插件包的替换在重启后应用于已驻留的模块。
