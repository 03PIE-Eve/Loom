# Loom 平台架构

Loom 是工作台的默认发行品牌。宿主、独立插件和构建工具通过 PluginRuntime 开发接口协作。名称、发行者和图稿由发行目录提供，运行、安装和更新各自使用稳定的技术标识。[运行身份与发行品牌](adr/0001-distribution-and-release.md)

| 模块 | 职责 |
| --- | --- |
| `src/core` | 实例调度、生命周期、服务依赖、任务和清理屏障。公开接口通过 `PluginRuntime::Core` 提供。 |
| `src/loader` | 配置解析和验证、目标修订、事务保存、文件观察、配置与 Kernel 协调。 |
| `src/module` | 清单、预检、模块目录、装载策略以及 Native C ABI 适配。Qt 模块也通过 ModuleManager 进入。 |
| `src/qt` | Qt 调度、线程和连接的生命周期适配、Qt 插件身份与资源边界。 |
| `src/replacement` | 候选代、依赖闭包、资源预留和状态迁移，协调模块替换及提交或回退。 |
| `src/ui` | 共享 UI 贡献门面和句柄，将调用转发给所属桌面实例。 |
| `src/extensions` | 工作台 SDK 和启动器共用的包预检、原生构件读取和回收支持。 |
| `app/plugin_workbench/bundles/default-plugins.json` | 默认安装插件的来源和身份。桌面、运行日志和工作区扩展分别在独立仓库构建。 |
| `contracts/workbench` | 启动器和随包插件之间按产品版本配套的服务与装配接口。 |
| `app/plugin_workbench` | 创建内核和调度器，挂载初始插件，选择工作区，协调启动和退出。 |
| `sdk` | 面向外部插件的受支持公开接口、CMake 包和通用 Qt 插件模板。 |

Core 可独立构建。配置、加载器和替换使用 Core 状态与契约。Windows 上，启动器和 Qt 插件使用同一兼容的共享 Core、Qt 和 UI 库。窗口组件由桌面插件负责。Native C ABI 使用单独的版本协商。加载器验证清单、文件摘要和运行时身份。 [Core 契约](core-contracts.md) · [Native C ABI](abi-v1.md) · [Qt SDK](sdk-consumer.md) · [发行边界](adr/0001-distribution-and-release.md)

`examples/` 和 `tests/` 提供平台 SDK 样例、通用夹具和装配验证，Core 和配置运行时样例位于 `examples/runtime/`。桌面实现及界面回归由桌面插件仓维护。上游调研的独立 Git 检出存放在平台工作树之外。 [插件仓库与装配](development.md#默认插件装配) · [测试矩阵](testing.md)

## 工作台装配

```mermaid
flowchart LR
    Profile[安装配置与用户偏好] --> Host[工作台启动器]
    Host --> Plugins[日志及选定桌面]
    Host --> Extensions[工作区扩展管理]
    Host --> Module[模块目录与装载器]
    YAML[工作区 session.yaml] --> Session[配置会话与运行驱动]
    Extensions --> Session
    Session --> Core[Core 实例与服务]
    Module --> Core
```

启动器读取安装角色、受保护身份和覆盖包，验证摘要并装配日志、扩展管理及选定桌面。默认和外部桌面使用同一版 Workbench 契约，发布页面、命令、输出和通知服务，可额外提供布局与状态栏服务。桌面窗口先绑定工作区再显示，确认实际就绪后才确认桌面选择和预装包试用。工作区读取或验证失败时显示宿主恢复窗口，保留工作区文件、桌面偏好及候选包。工作区目标的运行结果独立记录。

用户目录保存扩展安装版本、桌面设置和语言选择。`session.yaml` 保存模块、实例路径、启用目标及配置。宿主按目标核对业务构件摘要，再交给加载器。缺失扩展的声明保留在原位置，其子树等待补装。开发时可用 `--module` 装配单个清单。 [扩展与工作区](extensions.md) · [桌面与语言扩展](desktop-settings.md)

## 实例归属与关闭

Kernel 登记根实例，父实例持有子实例。只有已完成清理的同一 Kernel 根句柄可用于重挂。根完成清理后从活动索引移除，清理失败的记录仍可诊断。Native 和 Qt 模块默认驻留。宿主替换组件支持受控提交和恢复，工作台的产品包更新通过重启验证。 [模块替换](../src/replacement/README.md)

关闭时，配置会话固定目标修订并保存。保存失败时恢复写入准入，用户可以处理冲突后重试。转入关闭后，依次排空会话、业务消费者、桌面和 Kernel。启动器保留日志写入句柄记录最终清理结果，归档可由独立工具查询。 [运行日志](runtime-logging.md)

## 离线装配诊断

从工作台运行目录执行 `workbench-inspect.exe --workspace <目录> --json`，可读取安装包版本和摘要、覆盖包状态、桌面偏好及工作区实例声明。省略 `--json` 可查看文本报告。工具在独立控制台进程中只读运行，输出限于声明和诊断。实际激活结果由工作台确认。诊断发现输入错误时返回 1，参数错误返回 2。
