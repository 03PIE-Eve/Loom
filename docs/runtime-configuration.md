# 同代更新插件配置

[实施记录](runtime-progress.md) · [ADR 0013](adr/0013-in-place-configuration.md) · [安装树教程](sdk-consumer.md#只调整追踪容量) · [计划](plugin-runtime-1.0.md#part-8)

## M2-04　一次变更如何分类

从工作区进入时，先经同一份 `ConfigurationDefinitions` 解析、校验并识别来源。`ConfigurationSession::preview` 给出文档变化和当前驱动预计执行的动作。接受草稿时复查目标修订与来源，实际执行前再按当时的资源和占用复核。会话预览保留驱动的 `preflight` 入口，驱动装饰器可在此期间同步重入。内核通过 `ReconcileIntent::preview` 将本次规划结果交回会话。编辑器在预检期间收到新文字时必须丢弃旧草稿。仅调用 `previewChanges` 比较两份文档时没有运行对象，不能据此授权原位提交。

| 输入及当时状态 | 预计动作 | 结果与复验 |
| --- | --- | --- |
| 无许可、未绑定，或同时改容量与模式 | Restart | 按完整目标换代一次，旧缓冲不沿用。普通 `Instance::update` 始终保留原换代规则 |
| 改插件身份、域、有效依赖或要求重建 | Recreate | 先收回旧实例与租约。父项重建时，其下需要重挂的旧实例不接收原位动作 |
| 同一有效契约、Active、本代已登记、只改获准字段 | InPlace | 保存实例、代次、绑定、子树、监听和租约。每次成功只产生一个新操作号，实例修订加一 |
| 和运行配置相同，且无需恢复 | NoOp | 不调用准备函数，实例修订不动。若目标与运行值仍有差异，即使目标正文没变，也可以显式重试 |
| 目录不符、字段非法、过期草稿 | 拒绝 | 不接受新目标。冻结、退役、关闭继续受原门禁约束。已经过期的 InPlace 动作返回可重试的失败 |
| 接受目标后准备失败 | Failed | 会话保留失败目标和错误。运行记录、操作号和插件值仍为上一次成功结果。父项自动恢复也沿用旧值 |

字段许可只匹配规范 JSON 对象的顶层键，空名单默认关闭。比较时移除许可键并对剩余内容重新编码。嵌套同名键、空值和缺失等差异不能越过许可。插件自身也须校验完整输入。Core 不解析工作区或 YAML。

## M2-05　谁能读到哪份值

以同一代内 `one → two → three` 为例。初始实例修订为 1。每次业务调用在入口从 `ConfigCell<T>::read()` 取得一份指针，调用结束前持有。业务值可包含缓冲队列，准备函数须独立构造候选，不能修改原对象或通过共享内部指针修改在线资源。

| 观察者 | 第 3 次修订后的结果 |
| --- | --- |
| 修订 1 时取得的 Context 和派生域 | `config()` 仍为 one。用它登记清理，清理时仍得到 1 和 one |
| 修订 2 时新取得的 Context | `config()` 为 two，其清理快照为 2 和 two |
| 本代仍有效的 Context | `runningConfig()` 取得 3 和 three。失败、冻结、停止、过期或错误线程不能读取 |
| 已持有旧值的服务调用 | 即使在两次更新之后结束，仍读到 one。新的调用取得 three |
| 历史回执和后续激活 | 三份回执分别保留 1、2、3，epoch 相同。已有激活回执保留 1。重挂采用 three |

准备函数在 owner 线程同步执行，仅在 Loading 期间可登记一次。禁止等待、取新资源和外部 I/O。独立消费者明确调用 `updateInPlace`。宿主管理的实例须经所属驱动提交。最后一次准入核对后只交换已构造的值、正文、驱动中的配置正文和回执，并写入修订与操作号。随后记录 [ConfigApplied](runtime-diagnostics.md)。在此之前失败不会发布成功事件。

[core.in_place](../tests/unit/in_place.cpp) 覆盖同基准竞争、准备抛错、内层原位提交、普通更新或停止抢先、依赖撤回并排空调度、换版冻结并释放、失效上下文与激活失败后重试。内层原位写入返回 ConfigConflict。普通更新、停止、撤回和换版占用使外层未提交候选失效。准备期间推迟真实退役，调度器重入不能提前启动下一代。

## M2-06　追踪缓冲与工作区

[独立示例](../examples/runtime/trace_config_demo.cpp)与[会话用例](../tests/unit/configuration_in_place.cpp)共用[缓冲实现](../examples/runtime/trace_buffer.hpp)。以下配置只在测试目录登记。正式 Platform 仍固定为 512 条。

```yaml
formatVersion: 1
plugins:
  - id: r
    plugin: trace
    config: {maxRecords: 512}
    children:
      - {id: c, plugin: child}
```

| CTest 后缀 | 操作 | 核对结果 |
| --- | --- | --- |
| trace | 写入 1–12，容量改为 4，再改为 8 | 两次都保留 9–12。只订阅一次，子实例及所持租约不变。拒绝 0、513、浮点数和字符串，旧草稿不能覆盖新值 |
| save | 保存 4，连续提交 6 和 8，另一个写入者修改文件 | 6 被取代。未保存时独立重开读 4。保存冲突保留外部文本和运行值 8，显式重定基并保存后重开读 8 |
| fallback | 接受 4 后准备失败，重试时重入提交，再改模式、依赖和身份 | 失败时运行值仍为 512，重试生效为 4。内层提交被拒。混合变更完整换代，依赖、身份变化重建，无许可走普通换代 |
| dependency | 预览后撤销依赖，再恢复。另让准备失败的子项随父代重挂 | 过期动作不运行准备函数。恢复后可重新规划。子项重挂保持 4，显式重试后才接受 8 |
| recovery | 更新为 4，冻结、停止、候选激活失败、丢弃候选并恢复，再禁用和启用 | 换版捕获的配置为 4，恢复后新实例继续使用 4。停用已接受但尚未执行时，重复预览仍为 Disable。重挂不会隐式保存或回退到 512 |

目标修订记录会话接受顺序，运行修订属于单个实例，保存修订标记已落盘目标。三者可分别推进。保存用例用[受控写入器](../tests/support/session_writer.hpp)稳定复现冲突，重开时仅传入文件快照，不共享原会话对象。关闭会话可能刷新脏目标，因此未保存重开使用关闭前的文件快照。

## 复验

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug
ctest --preset core-gcc-debug --no-tests=error --output-on-failure \
  -R '^(core[.]in_place|sdk[.]trace_config_demo|p3[.]configuration_in_place_(trace|save|fallback|dependency|recovery))$'
```

Windows 另跑 `sdk.installed_core_consumer`，在搬迁后的安装树关闭 Qt 查找，分别运行夹具、编辑器和追踪示例。Qt C++ 插件因按值接收 Context，须用配套 SDK 重编。`p4.qt_preflight_legacy_context` 仅移除布局标记，核对拒绝发生于 DLL 映射之前。
