# 工作台与 UI 贡献

`PluginRuntime::Ui` 提供页面、命令、输出和通知的贡献服务。业务贡献绑定实例与激活代的 effect。在替换事务就绪期间保存待发布值，随共同提交公开，撤销时等待界面及捕获完整释放。[SDK 接入](../../docs/sdk-consumer.md)

`plugin_runtime_ui.dll` 提供业务插件调用的服务与句柄入口，每个入口调用所属桌面实例的后端。Ela 桌面插件实现窗口、配置界面和输出视图。运行日志插件维护持久化归档。 [插件仓库与装配](../../docs/development.md#默认插件装配) · [发行边界](../../docs/adr/0001-distribution-and-release.md)

`PluginRuntime::QtUiPluginSdk` 聚合共享 Core、Qt 及 Ui。插件页面工厂返回 QWidget，宿主负责导航和管理入口。正常退出时宿主等待 Kernel 与窗口关闭，再关闭调度器与 Qt 事件循环。[工作台装配](../../docs/architecture.md#工作台装配) · [SDK 接入](../../docs/sdk-consumer.md)
