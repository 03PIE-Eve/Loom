# 独立安装树与 Native ABI 验收

[M3-05](plugin-runtime-1.0.md#part-11) 使用与宿主同提交的开发版 SDK。先按[外部开发指南](sdk-consumer.md#先运行不依赖-qt-的组合示例)核对工具链和 SDK 摘要。发行版 2.1.0 的旧包不包含完整测试接口。

## 复验

在 x64 MSVC 开发终端准备匹配的 Qt 5.15.2，设置 `PLUGIN_RUNTIME_QT5152_ROOT`。在仓库根目录执行。生成器使用 Ninja，Release 使用动态 CRT。

```powershell
cmake --preset ela-msvc-release -DPLUGIN_RUNTIME_INSTALL_SDK=ON -DPLUGIN_RUNTIME_INSTALL_RUNTIME=OFF -DBUILD_TESTING=ON
if ($LASTEXITCODE -ne 0) { throw '配置失败' }
cmake --build --preset ela-msvc-release
if ($LASTEXITCODE -ne 0) { throw '构建失败' }
$env:Path = "$env:PLUGIN_RUNTIME_QT5152_ROOT/bin;$env:Path"
ctest --preset ela-msvc-release --no-tests=error --output-on-failure --test-output-size-passed 65536 --output-junit sdk-installation.xml -R '^sdk\.(installed_core_consumer|installed_native_consumer|workbench_prefix)$'
if ($LASTEXITCODE -ne 0) { throw '安装树验收失败' }
```

检查报告中三项均有结果。测试各自使用新的随机目录。Core、Native 和 Qt 消费者在安装完成后移动整个前缀，再从独立构建目录开始。平台测试程序负责装载，外部插件构建只取搬迁后的 SDK 和指定工具链。成功后删除临时目录，失败时保留现场。

[Qt 消费者](../tests/sdk/installed_consumer.cmake.in)另需已组装的工作台系统包，由[源码联装](../tools/test-platform-sources.ps1)提供 `PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS` 后运行 `sdk.installed_qt_consumer`。验收时单独核对该项结果。该项通过实际宿主创建并重开页面、安装桌面插件包、核验不兼容桌面的恢复与退出。单独通过 Qt 预检不足以证明宿主装载成功。

## 验收矩阵

| 路径 | 输入与可核对结果 |
| --- | --- |
| [Core](../tests/sdk/installed_core_consumer.cmake) | 禁用 Qt 查找，分别构建、链接、运行夹具、编辑器和追踪示例。用 MSVC 链接器读取三个进程及其 Core DLL 的依赖清单，检查没有 Qt 导入。 |
| [包配置](../tests/sdk/fixture/CMakeLists.txt) | 在导入目标前请求错误精确版本、模拟不匹配的完整编译器版本、选择静态 CRT。分别检查实际参与查找的版本或具体拒绝原因，确认未产生 Core 目标。随后使用原工具链正常导入。 |
| [混装前缀](../tests/sdk/workbench_prefix/CMakeLists.txt) | 先从另一前缀导入 PluginRuntime，再请求 WorkbenchHost 时须报告安装目录冲突。改为同一前缀后导入成功。 |
| [C11 独立工程](../tests/sdk/native/CMakeLists.txt) | 复用发现与业务夹具源文件，仅添加安装树的 C 头目录，不链接 Core、Qt 或宿主。每种 DLL 由独立进程执行，避免静态计数器和驻留映像相互影响。 |
| `base`、`prefix` | 基础表关闭可选能力及对应函数槽。扩展表保持 major，minor 加一，报告多 16 字节的尾部并要求 services 和 effects。两者都只写入 V1 前缀。查询和创建各一次，启动后关闭会话，核对实例已销毁、清理静止且无错误、代次账目为空。驻留策略下 DLL 留在进程直至退出。 |
| `major`、`short_table`、`required` | 分别变更业务 major、缩短表一字节、要求未知的最高位能力。[宿主](../tests/sdk/installed_native.cpp)核对发现通过、业务查询一次、`AbiMismatch` 发生在 `module.abi.table`、创建次数为零。 |
| `digest` | 沿用有效的基础 DLL，仅将清单摘要替换为 64 个零。检查 `module.hash` 拒绝且未创建模块代次。 |

Linux 可以使用相同 C 头和业务表夹具复查协商与同步启停。Windows 的文件固定、摘要预检、模块发现、DLL 装载与实际 Qt 工作台按相应 Windows 报告单独计入。


## 本轮 Windows 证据

[50199460968](https://github.com/03PIE-Eve/Loom/actions/runs/50199460968) 的 sdk-checks.xml 含 63 项，无失败或跳过。独立 Core 工程检查 SDK 版本、编译器、CRT 拒绝和动态依赖。混合前缀由 `sdk.workbench_prefix` 单独核验。基础表和扩展前缀各查询、创建一次并完成启动、销毁、驻留，没有残留资源。错误 major、短表、未知必需能力均查询一次且零创建。摘要不符未产生模块代次。上述记录见 `sdk.installed_native_consumer` 的原始输出。
