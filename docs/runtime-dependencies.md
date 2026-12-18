# 解释等待与动态消费

[M2-03 计划](plugin-runtime-1.0.md#part-7) · [设计决策](adr/0012-runtime-observation.md) · [对照测试](../tests/unit/dependency_diagnostics.cpp)

在 owner 线程从已有 `Instance` 读取三个互补视图。查询不会试运行插件、提交租约、更新依赖图或重新进行环检测。

| 要查的问题 | 读取入口 | 判断依据 |
| --- | --- | --- |
| 哪项激活条件尚未满足 | `dependencies()` | 固定声明和附加需求合并后的完整键、最低 minor、能力集及当前查找错误 |
| 什么导致上次激活失败 | `snapshot().value().failure` | 实际预检或激活的失败记录。环的每一条边见 `causes` |
| 哪些实际消费超出了声明 | `dynamicDependencies()` | 本代仍持有的未声明租约，包含实例、代次、绑定、服务键及退役是否向消费方传播 |

## 为什么撤回同一服务会影响不同实例

```text
父直接调用 consume                   父调用 observeService
direct                               parent
  └─ 未声明租约 → feature              └─ child
                                         └─ 声明租约 → feature
```

两条路径各提交一个租约。撤回 `feature` 会让 `direct` 的当前代退役，测试中的激活函数容许服务缺席，因此新代仍能启动。右侧只有 `child` 退役并回到 `Pending`，`parent` 的代次和上下文保持有效。可选增强若需独立启停，可用 [observeService 或 whenServices](sdk-consumer.md) 把消费放到子实例。

下表用示例编号展示 `direct` 在同一绑定上连续消费三次、更新配置、随后撤回服务的结果。

| 时点 | instance | epoch | binding | key | invalidatesOwner |
| --- | --- | --- | --- | --- | --- |
| 首次激活期间三次消费合计一行 | 11 | 1 | 7 | feature/v1，域 1 | true |
| 更新配置，新代重新消费 | 11 | 2 | 7 | feature/v1，域 1 | true |
| 服务退役，旧租约尚未释放 | 11 | 2 | 7 | feature/v1，域 1 | true |
| 已排空，新代没有消费成功 | 无记录 | | | | |

这是当前快照。重复查询不会消费记录。需要跨次去重时用 `(instance, epoch, binding)`。诊断只复制标识和键，不保存服务引用或插件类型信息。外部注册表中同名同类型的服务仍是独立绑定。显式消费外部注册表时 `invalidatesOwner=false`，消费方仍持有租约，提供者必须等它释放。

## 读懂等待原因

托管实例在激活预检时遇到缺失项就可以等待。`dependencies()` 会逐项检查，允许一次看到其余不匹配项。服务表随后发生变化时，当前查找结果和上次激活失败原因可能不同。

| 观察结果 | 示例 | 定位 |
| --- | --- | --- |
| `DependencyMissing` · `service.missing` | 当前域没有可见的目标主版本 | 核对服务名、主版本、隔离域及发布状态 |
| `DependencyVersion` · `service.type` | 要求 int，提供 double | 核对两端的 C++ 接口类型 |
| `DependencyVersion` · `service.minor` | 最低 minor 为 1，提供 0 | 对照合并后的最低版本与绑定元数据 |
| `DependencyVersion` · `service.capability` | 要求 write，提供者未声明 | 检查声明与附加需求的能力并集 |
| `DependencyCycle` · `failure.causes` | left 依赖 right，right 又依赖 left | 按顺序检查每条边的实例和服务键或父子关系 |

若实例已因环而失败，单看当前查找可能只看到两个尚未发布的服务，应先查失败链。这些示例供本地开发诊断使用。服务名和原始错误正文不能直接转入宿主日志。

## 复核

在已经配置的 Linux Core 构建树运行以下命令。测试逐项核对查询前后的真实消费者、声明边、父子关系、已提交租约数、激活评估批次与回调次数。

```sh
cmake --build --preset core-gcc-debug --target plugin_runtime_dependency_diagnostics_tests
ctest --preset core-gcc-debug --no-tests=error --output-on-failure -R '^core\.dependency_diagnostics$'
```
