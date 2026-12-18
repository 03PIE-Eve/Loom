# M1-01 独立插件测试夹具

## 决策

过去安装测试中的 Core 消费者只在配置时检查 CMake 目标，没有编译和运行真实插件。
新建独立的 `PluginRuntime::Testing` 组件，只有测试工程显式选择它才取得夹具头文件。
现有 `FakeScheduler`、`FakeClock` 和生产 Core 的导出面保持不变。用同一份
[外部工程源码](../tests/sdk/fixture/main.cpp) 覆盖源码树和搬迁后的安装树，
删除原先仅配置 Core 的重复探针。跨前缀工作台检查仍归 `sdk.workbench_prefix`。

夹具直接持有真实 Kernel，模拟服务由同一注册表发布。挂载、重试和停止使用生产接口，
避免另造一套状态机。调度器只在手动队列前增加一次性拒投，模拟请求未被接受的情况。
`drain` 排空调度队列，`advance` 先推进虚拟时钟再排空队列，两步共用预算。
推进不会自动跳到未来的期限。外部服务通过 `withdraw` 退役、排空并释放，
租约尚存时调用方待其静止后重试，再用 `publish` 提供新实现。

## 收尾与验收

在 owner 线程显式调用 `finish`，测试应断言其结果。先请求 Kernel 关闭，
再核对真实关闭回执、完整实例树、绑定和活动计时器。未完成时返回诊断并保留推进能力，
调用方释放闸门或撤销外部提供者后可再次核对。禁止以队列为空、超时或句柄析构推断清理完成。
关闭前需结束所有外部投递者。

- `sdk.fixture` 在可移植 Core 上运行，复现迟到、重试、替换、父停止、拒投和清理受阻。
- `sdk.installed_core_consumer` 要求 Windows x64、匹配 MSVC 和开启安装的共享 Core。
  单独搬迁 SDK，禁用 Qt 查找，按精确版本导入 Core 再选择 Testing，编译、链接并运行同一工程。

## 独立运行

按 [SDK 指南的独立运行步骤](sdk-consumer.md#先运行不依赖-qt-的组合示例) 从安装前缀根目录开始。
夹具工程另在安装树调用 `registerOwned` 与 `ScopedTimer::interval`，核对实际导入库、
计时和关闭后的资源状态。源码树中用以下命令复查同一份程序。

```sh
ctest --preset core-gcc-debug -R '^sdk[.](fixture|composition_demo)$' --no-tests=error
```
