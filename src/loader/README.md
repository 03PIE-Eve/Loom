# Loader

配置入口先解析工作区声明，再用宿主提供的定义目录验证配置和服务契约。已接受目标、实际运行和已保存修订各自有独立回执。宿主使用 `KernelReconcileDriver` 执行状态变更，业务实例由父实例或 Kernel 持有。 [工作区装配](../../docs/architecture.md#工作台装配)

| 目标 | 职责 |
| --- | --- |
| `PluginRuntime::Loader`、`PluginRuntime::ConfigYaml` | 规范路径和结构，按预算解析 YAML，保留位置和规范值，计算目标差异。 |
| `PluginRuntime::ConfigDefinitions`、`PluginRuntime::ConfigKernel` | 宿主将已验证模块身份、schema、Runtime 和服务约束装配到不可变目录。驱动在执行时核对可用性、替换占用及实际实例。 |
| `PluginRuntime::ConfigCoordinator` | 接受有基准修订的目标，串行执行动作，记录应用、等待依赖、失败或被更新目标替代。 |
| `PluginRuntime::ConfigSession`、`PluginRuntime::ConfigStore` | 预览和接受目标，跟踪磁盘基线与保存修订，处理并发冲突、显式 rebase 和关闭。 |
| `PluginRuntime::ConfigFileQt`、`PluginRuntime::ConfigStoreQt`、`PluginRuntime::ConfigIoQt` | 提供文件读取和事务保存。后台适配器还负责读写队列和文件监听，外部编辑需由宿主明确接受。 |
| `PluginRuntime::ConfigReplacement` | 为宿主替换协调配置提交与恢复。提交只合并实际受影响的路径和目录条目，共用原会话和驱动账目。 |

解析和结构模型可以独立于 Core 使用。运行与保存由宿主注入，Loader 的通用控制层保持无 Qt 和模块加载器依赖。配置验证可以调用宿主已登记的 schema，离线装配诊断只运行结构检查和已知身份校验。 [Core 契约](../../docs/core-contracts.md) · [替换协调](../replacement/README.md) · [测试入口](../../docs/testing.md)
