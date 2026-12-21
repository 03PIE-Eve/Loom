# Tool Files、Compaction 与 Observability 空闲换版

2026-12-21 开始。沿用[Materials 的验收方法](materials-hot-update.md)与[服务连接设计](adr/0016-idle-service-links.md)。工作台契约 9，PluginRuntime 1.0.0。真实模型和正式长稳继续暂缓。

| 顺序 | 原正式包 | 本轮验收 |
| --- | --- | --- |
| 1 | Tool Files 0.10.0 | 六个端口共同换代，检索、预览和目录操作可用，旧面板释放，消费者重新取得引用 |
| 2 | Compaction 0.6.0 | 两个压缩端口同代，网关不换代，取消和迟到结果不污染摘要。使用进程内受控输入，不连接模型端点 |
| 3 | Observability 0.2.0 | 追踪订阅只生效一次，能力目录、业务任务与其他服务继续工作。目录暂时缺失时仍能读取追踪服务 |

每项使用独立 Windows 测试档案。旧发行包升级到首个支持版本须读回旧运行代，重开使用新代。候选来自正式打包作业。另建两个不发布的递增版本，依次验证忙碌与取消、空闲换版、拒绝过期审阅、故障激活、回退及重开。分别核对进程、实际 DLL 摘要、代次、实例、调用结果、安装索引与工作区状态。历史包或测试包的声明判定不能代替验收。

## 共用验收入口

宿主提供 [Windows 脚本](../tests/installed_update/verify.ps1)和工作台探针。业务仓库通过 `tests/hot_update` 提供场景、指定 SHA-256 的历史包与消费方、下一版及故障包的构建目标。工作流在独立目录检出宿主和契约，从发行构建取候选。运行 `./loom/tests/installed_update/verify.ps1 -Project .`。每个场景分别验证直接订阅和真实配套，输出 `build/evidence`。测试版本只能留在隔离目录。

Linux Core 在带授权与缺少授权两种条件下验证了双端口、转发和下游的实际影响范围。候选和恢复阶段不能提前运行外部观察者，遗漏声明、变更端口和重复创建均受阻。完整回归 513 项通过。Windows 实载结果另列。

## 首轮试验

- [Tool Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50703259229) 直接模式与 UI 0.14.3、Session 0.14.0、Harness 0.18.0 联装共 6 个阶段通过。联装进程 2648 审阅 12 个实例。文件实例 5 → 71 → 73。两次退役分别验证 9 个旧引用不可用和旧面板已销毁。
- [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/50703263128) 直接模式与 Session 0.14.0 联装共 6 个阶段通过。联装进程 8148 的压缩实例 5 → 35 → 37。保留原网关和会话引用，每代都验证测量、取消和迟到应答被丢弃。
- [故障保留检查](https://github.com/03PIE-Eve/Loom/actions/runs/50703244438) 发现三个故障场景的保留对象数未变，但每例多出 96 字节。将两个常驻关联表改为复用原有的按需订阅记录，保持基线原值。后续以最终主线结果为准。
