# M1-04 与 M1-06　跨服务注册和监听器的归属

## 设计决定

一次服务调用结束后，命令、路由和监听器可能仍在提供者的索引里。调用租约只覆盖此次调用。要让停用甲仅撤销甲的注册，提供者必须拿到甲本代的 `Context`，将撤销步骤登记到甲的 effect。

```text
甲 Context ── effect ── 撤销甲的记录 ── 等待甲的在途回调
                            ↑
提供者索引 ── 键、注册号、准入谓词、业务入口
                            ↓
乙 Context ── effect ── 撤销乙的记录 ── 等待乙的在途回调
```

隐式读取线程上的调用者会混淆异步回调和重入。再建一张全局注册表会复制服务的索引。这里选择显式传入 owner，复用 `Context::effect` 和进程内唯一的操作号。已有接口沿用各自的发布屏障、错误协议与清理流程。自定义服务使用 [registerOwned](../sdk/include/plugin_runtime/registration.hpp) 时可以删去重复的清理登记、安装失败门禁和代次检查。

## 自定义服务的命名注册

下面的片段演示索引中的一条记录。`routes` 指向服务持有的索引，`work` 持有本次注册的回调和已接受任务。索引的生命周期须覆盖清理，回调不得保存借用的服务引用。

```cpp
return registerOwned(owner, "route." + name,
    [routes, name, work](OperationId id, std::function<bool()> active) {
        if (!routes->try_emplace(name, Route{id, std::move(active), work}).second)
            return Result<void>::failure(makeError(ErrorCode::ServiceConflict, name));
        return Result<void>::success();
    },
    [routes, name, work](OperationId id) {
        auto it = routes->find(name);
        if (it != routes->end() && it->second.id == id)
            routes->erase(it);
        return work->drain();
    });
```

- 所有操作在 owner 线程进行。服务先核对与调用者的调度器归属。安装同步进行，先登记清理再写入索引。即使安装失败或抛错，清理也会执行，因此只撤回匹配本次注册号的记录。
- 提供者在执行、排队后进入以及可能发生重入的谓词返回后，复查索引里的注册号并调用 `active()`。安装未完成、失败、提前关闭、作用域退役或跨代时不可调用。此检查不替代权限判断或服务发布屏障。
- 先为已接受的回调保留寿命，再进入用户代码。撤销即停止接受，返回的任务要覆盖最后一个在途任务和捕获的释放。失败时由 effect 保留清理闭包，查看 `token.snapshot().value().label`、`retainedCleanups` 和关闭报告。不能在回调中等待自己的关闭。
- `Result<EffectToken>` 表示登记是否获准。激活函数还要返回或等待 `token.ready()`。提前撤销调用 `token.close()`，核对 `CleanupReport::quiescent`。丢弃句柄不会撤销。

## 已有适配器

| 资源 | 登记和回执 | 退役与错误 |
| --- | --- | --- |
| [命令](../sdk/include/plugin_runtime/ui/commands.hpp) | `commands.add(owner, spec)` 后观察 `ready()` | `execute()` 的任务覆盖异步工作。关闭报告等待在途调用排空。 |
| [事件](../sdk/include/plugin_runtime/event.hpp) | `bus.on(owner, key, callback)` 或 `bus.onAsync(...)` 后观察 `ready()` | 显式指定事件域。分发先固定快照，再逐项检查有效性。同步 emit 和异步 serial 首错终止，parallel 按监听器编号汇总，observe 逐个隔离。 |
| [平台能力](https://github.com/03PIE-Eve/Loom-Platform/blob/a154c67f/src/capability.cpp#L30-L69) | `caps.observe(owner, listener)` 使用订阅者的作用域。 | `publish` 按发布者的注册号撤销，避免旧清理删掉新路由。 |
| [Qt 信号](../sdk/include/plugin_runtime/qt/connection.hpp) | `QtConnection::observe(owner, scheduler, sender, signal, callback)` 后观察 `ready()` | 需要参数时用 `observeValues`。回调返回覆盖实际工作的任务。观察 `close()` 的 Task、连接快照及实例关闭报告。 |

这些适配器已将资源登记到 owner。直接传入实际使用方，避免嵌套另一组清理。详见 [Qt 样例](../examples/qt/connection_demo.cpp) 和 [事件样例](../examples/runtime/event_demo.cpp)。

## 验收入口

- `sdk.registration` 对照两个调用者的命名注册与独立订阅，检查同名换代、失败回滚、重入停止和异步排空。[测试源码](../tests/unit/registration.cpp)
- `w2.cleanup_errors` 和 `w2.retains_failed_closure` 单独核对撤销失败后的错误及保留闭包。故障保留量按[内存基线](p1-memory.md)复核。
- `w6.events_*` 覆盖 once 重入、过滤时关停、跨域事件、旧代排队分发、分发中注销和异步异常。[测试源码](../tests/unit/events.cpp)
- 在 Qt 构建运行 `ctest --preset ela-msvc-release -R '^p3[.]qt_connection_' --no-tests=error`。核对旧代票据丢弃、关闭后原生对象已销毁，排队数、在途数和载荷数均为零。[测试源码](../tests/qt/connection.cpp)
