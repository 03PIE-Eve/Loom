# 运行日志接入

工作台按安装配置挂载运行日志服务，再装配选定的桌面。启动器、工作区扩展和桌面通过工作台契约共享本次运行的日志写入入口。关闭期间，启动器保留写入入口直到内核清理结束。归档由运行日志插件写入，桌面可以读取历史运行。 [工作台装配](architecture.md#工作台装配) · [实例归属与关闭](architecture.md#实例归属与关闭)

Qt 插件通过宿主输出服务写入。Native 插件调用 ABI 日志接口时，`PLUGIN_RUNTIME_OK` 表示宿主已将记录复制进实例的有界内存。宿主配置接收端且实例获准发布后，记录才会异步投递。 [Qt SDK](sdk-consumer.md) · [Native ABI](abi-v1.md)

空工作台的默认工作区位于 `%LOCALAPPDATA%/PluginWorkbench-79f2e725/platform-workspace`。也可通过 `--workspace` 或 `tools/desktop.ps1 -Workspace` 指定工作区。归档路径、保留策略和只读查询命令由运行日志仓库维护。 [运行日志插件](https://github.com/03PIE-Eve/Loom-Runtime-Logs)
