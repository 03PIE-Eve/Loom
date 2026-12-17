/** @file diagnostics.cpp
 * @brief 验证宿主运行日志的收据关联、快照对账、丢包恢复和接收端重入。
 */
#include "diagnostics.hpp"
#include "lifecycle.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <plugin_runtime/replacement_operation.hpp>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace plugin_runtime;
using namespace plugin_runtime::host;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " at " + std::to_string(__LINE__)); } while (false)

namespace {
/** @brief 一个父服务、一个真实消费子实例，日志可独立挂接和停止。 */
struct Scene {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(scheduler);
    std::shared_ptr<RuntimeDiagnostics> log = std::make_shared<RuntimeDiagnostics>(kernel, scheduler);
    std::vector<DiagnosticRecord> rows;
    int starts = 0;
    const ServiceKey key{"SECRET-service"};
    Runtime runtime = kernel->registerPlugin("SECRET-source", [this](Context context) {
        context.provide(key, std::make_shared<int>(++starts)).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>(key)}).value();
    LifecycleService service{kernel, scheduler, [this](const std::string& id) {
        PluginSnapshot info;
        info.moduleId = id;
        info.runtime = runtime.id();
        return Result<PluginSnapshot>::success(std::move(info));
    }};

    /** @brief 从首次激活开始记录；配置与服务名中的标记均不得出现在日志中。 */
    Scene()
    {
        service.setDiagnostics(log);
        attach();
        const auto root = kernel->mount(runtime, "SECRET-prompt").value();
        scheduler->runUntilIdle().value();
        const auto active = root.whenActiveAfter().tryResult();
        CHECK(active && active->hasValue());
        const auto child = active->value().inject(Runtime([this](Context ctx) {
            ctx.consume<int>(key).value();
            ++starts;
            return completedTask();
        }, {ServiceRequirement::of<int>(key)}), "SECRET-token").value();
        scheduler->runUntilIdle().value();
        CHECK(child.snapshot().value().state == InstanceState::Active && starts == 2);
    }

    /** @brief 每次恢复使用同一条记录序列，断言放在可捕获写入异常的回调之外。 */
    void attach() { log->setSink([this](const DiagnosticRecord& row) { rows.push_back(row); }); }

    /** @brief 通过真实审阅和完成路径执行一次受控事务。失败保留原始回执供调用方核验。 */
    OperationId execute(Action action)
    {
        const bool install = action == Action::Install;
        auto preview = service.preview({action, "org.loom.SECRET-module", std::string(64, 'a'), "2.0.0",
                                        install ? ApplyMode::OnRestart : ApplyMode::WhenIdle}).value();
        CHECK(preview.affected.size() == (install ? 0u : 2u));
        const auto id = service.submit(preview, [install](const OperationPreview&) {
            if (install) return Result<Execution>::success({completedTask(), {}});
            auto error = makeError(ErrorCode::RecoveryFailed, "SECRET-body");
            error.entryPath = "/tmp/SECRET-path";
            error.causes.push_back(makeError(ErrorCode::CallbackFailed, "SECRET-token"));
            return Result<Execution>::failure(std::move(error));
        }).value();
        const auto done = service.completion(id).value();
        service.advance().value();
        CHECK(done.isReady() && done.tryResult()->hasValue() == install && !service.current());
        const auto outcome = service.observe(id).value();
        CHECK(outcome.phase == (install ? Phase::Applied : Phase::Failed));
        if (!install) CHECK(outcome.error && outcome.error->message == "SECRET-body");
        return id;
    }

    /** @brief 与内核真实树及服务表核对每个实例和绑定，重读不得增加激活或租约。 */
    void reconcile()
    {
        const auto tree = kernel->snapshot(KernelView::Tree).value();
        const auto bindings = kernel->services().dependencyGraph().value().bindings;
        const auto view = log->resync().value();
        CHECK(tree.instances.size() == 2 && view.instances.size() == tree.instances.size());
        for (const auto& member : tree.instances) {
            const auto item = std::find_if(view.instances.begin(), view.instances.end(),
                [&](const auto& row) { return row.instance == member.instance; });
            CHECK(item != view.instances.end() && item->parent == member.parent && item->runtime == member.runtime);
            CHECK(item->epoch == member.epoch && item->revision == member.revision && item->state == member.state);
            CHECK(item->committedLeases == member.committedLeases && !item->error && !item->deliveryBlocked);
        }
        CHECK(bindings.size() == 1 && bindings[0].binding.committedLeases == 1 && view.bindings.size() == 1);
        CHECK(view.bindings[0].binding == bindings[0].binding.id && view.bindings[0].provider == bindings[0].provider);
        CHECK(view.bindings[0].state == BindingState::Published && starts == 2 && scheduler->pending() == 0);
    }

    /** @brief 退出时检查所有记录及两条关闭屏障。 */
    void close()
    {
        const auto closed = kernel->close();
        scheduler->runUntilIdle().value();
        const auto stopped = log->close();
        scheduler->runUntilIdle().value();
        CHECK(closed.isReady() && closed.tryResult()->value().quiescent);
        CHECK(stopped.isReady() && stopped.tryResult()->value().quiescent && starts == 2);
        CHECK(std::count_if(rows.begin(), rows.end(), [](const auto& row) {
            return row.text.find("runtime event=Activated ") == 0;
        }) == 2);
        for (const auto& row : rows) CHECK(row.text.find("SECRET") == std::string::npos);
        scheduler->close();
    }
};

/** @brief 首次快照、安装及换版收据互相独立；回调重入写入和查询都不会再次调用接收方。 */
void receipts()
{
    Scene scene;
    bool nested = false, writing = false;
    scene.log->setSink([&](const DiagnosticRecord& record) {
        if (writing) { nested = true; return; }
        writing = true;
        scene.rows.push_back(record);
        scene.log->receipt(DiagnosticAction::Configuration, allocateOperationId());
        scene.log->resync().value();
        writing = false;
    });
    const auto install = scene.execute(Action::Install);
    const auto update = scene.execute(Action::Update);
    CHECK(!nested && !writing && install != update);
    const auto tree = scene.kernel->snapshot(KernelView::Tree).value();
    CHECK(std::count_if(scene.rows.begin(), scene.rows.end(), [&](const auto& row) {
        return row.operation == install && !row.error && row.text.find("receipt=Installation ") != std::string::npos;
    }) == 1);
    for (const auto& member : tree.instances) {
        const auto fields = " revision=" + std::to_string(member.revision) + " instance=" + std::to_string(member.instance.value()) + " ";
        CHECK(std::count_if(scene.rows.begin(), scene.rows.end(), [&](const auto& row) {
            return row.operation == update && row.error == ErrorCode::RecoveryFailed &&
                   row.text.find("receipt=Replacement ") != std::string::npos && row.text.find(fields) != std::string::npos;
        }) == 1);
    }
    // 预检失败没有恢复动作。提交后通知失败也不能仅凭 committed 记录成功。
    ReplacementReport failed;
    failed.operation = allocateOperationId();
    failed.errors.push_back(makeError(ErrorCode::ConfigConflict, "SECRET-configuration"));
    scene.log->replacement(failed, update);
    CHECK(scene.rows.back().operation == failed.operation && scene.rows.back().error == ErrorCode::ConfigConflict);
    failed.committed = true;
    failed.resourcesRetained = true;
    failed.instances.push_back({tree.instances.front().instance, tree.instances.back().instance});
    failed.errors.front() = makeError(ErrorCode::CallbackFailed, "SECRET-notification");
    scene.log->replacement(failed, update);
    CHECK(scene.rows.back().error == ErrorCode::CallbackFailed);
    CHECK(scene.rows.back().text.find("retained=1") != std::string::npos);
    CHECK(scene.rows.back().text.find(" instance=" + std::to_string(tree.instances.back().instance.value()) + " ") != std::string::npos);
    scene.attach();
    scene.reconcile();
    scene.close();
}

/** @brief 分别制造内核环覆盖和日志暂停期间的缓存溢出，恢复后只交付保留下来的尾部。 */
void overflow()
{
    Scene scene;
    const auto cursor = scene.log->resync().value().cursor;
    for (std::size_t i = 0; i < lifecycleCapacity; ++i) {
        auto transient = scene.kernel->services().stage({"temporary"}, std::make_shared<int>(1)).value();
        transient.publish().value();
        transient.retire().value();
        transient.release().value();
    }
    scene.scheduler->runUntilIdle().value();
    const auto view = scene.kernel->lifecycleSnapshot().value();
    CHECK(view.lostThrough > cursor);
    const auto gap = std::find_if(scene.rows.begin(), scene.rows.end(), [](const auto& row) {
        return row.text.find("runtime gap ") == 0;
    });
    CHECK(gap != scene.rows.end() && gap + 1 != scene.rows.end());
    CHECK((gap + 1)->text.find("runtime snapshot cursor=" + std::to_string(view.cursor) + " ") == 0);
    scene.reconcile();
    scene.log->setSink({});
    const auto start = scene.rows.size();
    const auto related = allocateOperationId();
    std::vector<OperationId> ids;
    for (std::size_t i = 0; i < lifecycleCapacity + 3; ++i) {
        ids.push_back(allocateOperationId());
        scene.log->receipt(DiagnosticAction::Configuration, ids.back(), related, i + 1);
    }
    CHECK(scene.rows.size() == start);
    scene.attach();
    CHECK(scene.rows.at(start).text == "runtime dropped=3");
    for (std::size_t i = 0; i < lifecycleCapacity; ++i) {
        const auto& row = scene.rows.at(start + 1 + i);
        CHECK(row.operation == ids.at(i + 3));
        CHECK(row.text.find(" related=" + std::to_string(related.value()) + " revision=" + std::to_string(i + 4) + " ") != std::string::npos);
    }
    CHECK(scene.rows.at(start + 1 + lifecycleCapacity).text.find("runtime snapshot ") == 0);
    scene.reconcile();
    scene.close();
}

/** @brief 输出抛错不影响业务结算；刷新历史时关闭，再创建新桥接只读当前树。 */
void restart()
{
    Scene scene;
    int failed = 0;
    scene.log->setSink([&](const DiagnosticRecord& row) {
        if (row.text.find("runtime receipt=") == 0) {
            ++failed;
            throw std::runtime_error("SECRET-sink");
        }
    });
    scene.execute(Action::Install);
    CHECK(failed == 1);
    const auto start = scene.rows.size();
    scene.attach();
    CHECK(scene.rows.at(start).text == "runtime dropped=1");
    scene.log->setSink({});
    const auto operation = scene.execute(Action::Update);
    std::optional<Task<CleanupReport>> stopped;
    std::weak_ptr<int> payload;
    bool alive = false;
    scene.log->setSink([&, held = std::make_shared<int>(1)](const DiagnosticRecord& row) {
        payload = held;
        const auto weak = payload;
        auto& duringCallback = alive;
        scene.rows.push_back(row);
        stopped.emplace(scene.log->close());
        duringCallback = !weak.expired();
    });
    scene.scheduler->runUntilIdle().value();
    CHECK(stopped && stopped->isReady() && stopped->tryResult()->value().quiescent);
    CHECK(alive && payload.expired() && scene.rows.back().operation == operation);
    std::weak_ptr<RuntimeDiagnostics> old = scene.log;
    scene.log.reset();
    CHECK(old.expired());
    const auto size = scene.rows.size();
    scene.execute(Action::Install);
    CHECK(scene.rows.size() == size);
    scene.log = std::make_shared<RuntimeDiagnostics>(scene.kernel, scene.scheduler);
    scene.service.setDiagnostics(scene.log);
    scene.attach();
    scene.scheduler->runUntilIdle().value();
    CHECK(scene.rows.at(size).text.find("runtime snapshot ") == 0);
    scene.reconcile();
    scene.close();
}
} // namespace

/** @brief 每种故障独用内核及调度队列。 */
int main()
{
    try {
        receipts();
        overflow();
        restart();
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
