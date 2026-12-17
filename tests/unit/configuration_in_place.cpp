/** @file configuration_in_place.cpp
 * @brief 从工作区预览到实际追踪服务，验证原位更新、回退分类、保存与换版恢复。
 */
#include "../../src/loader/configuration_commit_p.hpp"
#include "../support/kernel_definition.hpp"
#include "../support/session_writer.hpp"
#include "trace_buffer.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::loader;

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)

/** @brief 从工作区文本入口经过规范化、schema 和驱动预检。 */
std::string workspace(const std::string& fields, const std::string& extra = {}, const std::string& plugin = "trace")
{
    return "formatVersion: 1\nplugins: [{id: r, plugin: " + plugin + ", config: {maxRecords: " + fields + "}" +
           extra + "}]\n";
}

/** @brief 只装配驱动。交给会话后由会话独占 apply 和 close。 */
struct TraceKernel {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(scheduler);
    EventBus<int> events{scheduler};
    std::function<Result<void>()> onPrepare;
    int preparations = 0;
    Runtime runtime = trace_demo::plugin(events, [this] {
        ++preparations;
        return onPrepare ? onPrepare() : Result<void>::success();
    });
    std::shared_ptr<KernelReconcileDriver> driver;

    /** @brief 同一插件分别登记带许可和不带许可的定义，子插件真实持有服务租约。 */
    TraceKernel()
    {
        events.declare(trace_demo::input, EventMode::Emit).value();
        kernel->registerRuntime("trace", runtime).value();
        ConfiguredPlugin trace{{"trace", {}, trace_demo::validate}, runtime};
        trace.configurableInject = {ServiceRequirement::of<int>({"extra"})};
        trace.inPlaceFields = {"maxRecords"};
        auto plain = kernel->registerRuntime("plain", trace_demo::plugin(events)).value();
        auto child = kernel->registerPlugin("child", [](Context) { return completedTask(); },
                                            {ServiceRequirement::of<trace_demo::Buffer>(trace_demo::output)}).value();
        auto parent = kernel->registerPlugin("parent", [](Context) { return completedTask(); },
                                             {ServiceRequirement::of<int>({"extra"})}).value();
        auto definitions = ConfigurationDefinitions::create(
            {trace, {{"plain", {}, trace_demo::validate}, plain}, testing::kernelDefinition("child", child),
             testing::kernelDefinition("parent", parent)}).value();
        driver = KernelReconcileDriver::configured(scheduler, kernel, definitions);
    }

    /** @brief 只在调度器排空后读取真实回执，未结算直接失败。 */
    template <class T> T settle(Task<T> task)
    {
        scheduler->runUntilIdle().value();
        CHECK(task.isReady());
        return task.tryResult()->value();
    }

    /** @brief 外部服务恢复后推进真实依赖协调和后台重挂。 */
    ProviderHandle provideExtra()
    {
        auto extra = kernel->services().stage({"extra"}, std::make_shared<int>(2)).value();
        extra.publish().value();
        scheduler->runUntilIdle().value();
        return extra;
    }

    /** @brief 撤销外部服务，等消费者释放全部租约后再释放绑定。 */
    void retire(const ProviderHandle& extra)
    {
        extra.retire().value();
        settle(extra.whenUnused());
        extra.release().value();
    }

    /** @brief 从运行记录核对真实实例，避免把目标配置当作运行结果。 */
    Instance active() const
    {
        auto row = driver->snapshot().value().at(0);
        CHECK(row.path == "r" && row.state == InstanceState::Active);
        auto instance = kernel->findInstance(row.instance).value();
        const auto context = instance.whenActiveAfter().tryResult();
        CHECK(context && context->value().config() == row.configuration.config);
        return instance;
    }

    /** @brief 从服务绑定读取当次调用的真实值，并核对监听器没有重复注册。 */
    void expect(std::size_t capacity, const std::vector<int>& records) const
    {
        CHECK(events.snapshot().value().liveListeners == 1);
        auto ref = kernel->services().find<trace_demo::Buffer>(trace_demo::output).value();
        std::size_t limit = 0;
        std::vector<int> actual;
        ref.withService([&](const trace_demo::Buffer& buffer) {
            limit = buffer.capacity();
            actual = buffer.records();
        }).value();
        CHECK(limit == capacity && actual == records);
    }

    /** @brief 关闭须释放服务、子租约和事件监听器。 */
    void closeKernel()
    {
        CHECK(events.snapshot().value().liveListeners == 0 && kernel->services().snapshot().value().empty());
        CHECK(settle(kernel->close()).quiescent);
        scheduler->close();
    }
};

/** @brief 每次重开只接收磁盘快照，不共享运行对象、目录或修订号。 */
struct Scene : TraceKernel {
    std::shared_ptr<testing::SessionWriter> writer = std::make_shared<testing::SessionWriter>();
    std::unique_ptr<ConfigurationSession> session;

    /** @brief 基线不自动应用，仍经由预览和接受。 */
    explicit Scene(std::optional<ConfigurationFileSnapshot> disk = {})
    {
        if (disk)
            writer->disk = std::move(*disk);
        session = std::make_unique<ConfigurationSession>(scheduler, driver, writer, writer->disk);
    }

    /** @brief 对比预览和历史操作。未改变的子项也必须保持同一分类。 */
    PlanReport apply(const std::string& text, ChangeKind expected, PlanOutcome outcome = PlanOutcome::Applied)
    {
        auto draft = session->preview(text).value();
        const auto& changes = draft.changes().entries;
        CHECK(!changes.empty() && changes.front().path == "r" && changes.front().kind == expected);
        auto accepted = session->apply(draft).value();
        auto report = settle(accepted.settled);
        CHECK(report.revision == accepted.revision && report.outcome == outcome);
        CHECK(report.entries.size() == changes.size());
        for (std::size_t i = 0; i < changes.size(); ++i) {
            CHECK(report.entries[i].operation.path == changes[i].path);
            CHECK(report.entries[i].operation.kind == changes[i].kind);
        }
        return report;
    }

    /** @brief 工作区必须先完成保存并排空所有拥有的实例。 */
    void close()
    {
        settle(session->close());
        closeKernel();
    }
};

/** @brief 在成功预检后拒绝生成候选，区分运行失败和 schema 拒绝。 */
Result<void> rejectPreparation()
{
    return Result<void>::failure(makeError(ErrorCode::ConfigInvalid, "trace preparation failed"));
}

/** @brief 依次缩容、扩容和拒绝非法输入，原代绑定、子实例及其租约始终有效。 */
void trace()
{
    Scene scene;
    const std::string child = ", children: [{id: c, plugin: child}]";
    scene.apply(workspace("512", child), ChangeKind::Add);
    const auto initial = scene.active().snapshot().value();
    const auto binding = scene.kernel->services().snapshot().value().at(0);
    const auto consumer = scene.driver->snapshot().value().at(1);
    CHECK(binding.committedLeases == 1 && consumer.parentEpoch == initial.epoch);
    for (int id = 1; id <= 12; ++id)
        scene.events.emit(trace_demo::input, id).value();
    auto stale = scene.session->preview(workspace("6", child)).value();
    const auto shrink = scene.apply(workspace("4", child), ChangeKind::InPlace);
    CHECK(shrink.entries.at(1).operation.kind == ChangeKind::NoOp);
    CHECK(scene.active().snapshot().value().revision == initial.revision + 1);
    scene.expect(4, {9, 10, 11, 12});
    CHECK(scene.session->apply(stale).error().code == ErrorCode::ConfigConflict);
    const auto grow = scene.apply(workspace("8", child), ChangeKind::InPlace);
    scene.expect(8, {9, 10, 11, 12});
    const auto operation = scene.active().operation().value().id;
    for (const auto* invalid : {"0", "513", "3.5", "'4'"}) {
        CHECK(!scene.session->preview(workspace(invalid, child)).hasValue());
        CHECK(scene.session->snapshot().value().coordinator.desiredRevision == grow.revision);
        scene.expect(8, {9, 10, 11, 12});
    }
    scene.apply(workspace("8", child), ChangeKind::NoOp);
    const auto current = scene.active().snapshot().value();
    const auto held = scene.kernel->services().snapshot().value().at(0);
    const auto retained = scene.driver->snapshot().value().at(1);
    CHECK(current.instance == initial.instance && current.epoch == initial.epoch);
    CHECK(current.revision == initial.revision + 2);
    CHECK(scene.active().operation().value().id == operation && scene.preparations == 2);
    CHECK(held.id == binding.id && held.committedLeases == 1);
    CHECK(retained.instance == consumer.instance && retained.epoch == consumer.epoch);
    CHECK(retained.parentEpoch == initial.epoch);
    scene.events.emit(trace_demo::input, 13).value();
    scene.expect(8, {9, 10, 11, 12, 13});
    scene.close();
}

/** @brief 两个快速提交先淘汰中间目标。重开仅读可见文件，外部冲突须显式重定基。 */
void saving()
{
    Scene scene;
    scene.apply(workspace("512"), ChangeKind::Add);
    const auto saved = scene.apply(workspace("4"), ChangeKind::InPlace).revision;
    CHECK(scene.settle(scene.session->save(saved).value()).outcome == SaveOutcome::Written);
    scene.events.emit(trace_demo::input, 7).value();
    auto superseded = scene.session->apply(scene.session->preview(workspace("6")).value()).value();
    const auto latest = scene.apply(workspace("8"), ChangeKind::InPlace).revision;
    CHECK(scene.settle(superseded.settled).outcome == PlanOutcome::Superseded);
    CHECK(scene.preparations == 2 && scene.active().snapshot().value().revision == 3);
    const auto dirty = scene.session->snapshot().value().store;
    CHECK(dirty.desiredRevision == latest && dirty.persistedRevision == saved && dirty.dirty);
    // close 会刷新脏目标，所以需要在首次会话仍打开时用已有磁盘快照模拟重开。
    Scene unsaved(scene.writer->disk);
    unsaved.apply(unsaved.writer->disk.text, ChangeKind::Add);
    unsaved.expect(4, {});
    unsaved.close();

    const auto external = workspace("2");
    scene.writer->disk = {{scene.writer->disk.version.path, true, std::string(64, 'f')}, external};
    auto conflict = scene.settle(scene.session->save(latest).value());
    CHECK(conflict.outcome == SaveOutcome::Conflict && scene.writer->disk.text == external);
    const auto store = scene.session->snapshot().value().store;
    CHECK(store.external && store.external->text == external && store.dirty && store.persistedRevision == saved);
    scene.expect(8, {7});
    scene.session->rebaseExternal(latest).value();
    CHECK(scene.settle(scene.session->save(latest).value()).outcome == SaveOutcome::Written);
    const auto written = scene.session->snapshot().value().store;
    CHECK(!written.dirty && written.persistedRevision == latest);
    CHECK(scene.writer->disk.text == written.desired->source().normalizedYaml());
    scene.close();
    Scene reopened(scene.writer->disk);
    reopened.apply(reopened.writer->disk.text, ChangeKind::Add);
    reopened.expect(8, {});
    reopened.close();
}

/** @brief 准备失败后按运行差异重试。混合字段、依赖、插件身份和无许可分别验证回退动作。 */
void fallback()
{
    Scene scene;
    scene.apply(workspace("512"), ChangeKind::Add);
    scene.events.emit(trace_demo::input, 7).value();
    const auto before = scene.active().snapshot().value();
    scene.onPrepare = rejectPreparation;
    const auto failed = scene.apply(workspace("4"), ChangeKind::InPlace, PlanOutcome::Failed);
    CHECK(failed.entries.at(0).status == EntryStatus::Failed && !failed.errors.empty());
    const auto state = scene.session->snapshot().value();
    CHECK(state.coordinator.desired->source().structure().entries().at("r").config == R"({"maxRecords":4})");
    CHECK(state.coordinator.running.at(0).configuration.config == R"({"maxRecords":512})");
    CHECK(state.store.dirty && !state.store.persistedRevision && state.store.desiredRevision == failed.revision);
    CHECK(scene.active().snapshot().value().revision == before.revision);
    scene.expect(512, {7});
    // 准备期间允许查看另一个目标，却不能重入接受它而让外层提交落到错误的期望修订。
    scene.onPrepare = [&] {
        auto competing = scene.session->preview(workspace("5")).value();
        CHECK(scene.session->apply(competing).error().code == ErrorCode::ConfigConflict);
        return Result<void>::success();
    };
    CHECK(!scene.session->preview(workspace("4")).value().changes().desiredChanged);
    scene.apply(workspace("4"), ChangeKind::InPlace);
    scene.onPrepare = {};
    CHECK(scene.active().snapshot().value().revision == before.revision + 1);
    scene.expect(4, {7});

    scene.apply(workspace("8, mode: brief"), ChangeKind::Restart);
    const auto restarted = scene.active().snapshot().value();
    CHECK(scene.preparations == 2 && restarted.instance == before.instance && restarted.epoch > before.epoch);
    scene.expect(8, {});
    auto extra = scene.provideExtra();
    scene.apply(workspace("5, mode: brief", ", inject: [extra/v1]"), ChangeKind::Recreate);
    const auto dependent = scene.active().snapshot().value();
    CHECK(dependent.instance != restarted.instance && extra.snapshot().value().committedLeases == 1);
    scene.expect(5, {});
    scene.apply(workspace("6, mode: brief"), ChangeKind::Recreate);
    const auto independent = scene.active().snapshot().value();
    CHECK(independent.instance != dependent.instance && extra.snapshot().value().committedLeases == 0);
    scene.retire(extra);
    scene.apply(workspace("7, mode: brief", {}, "plain"), ChangeKind::Recreate);
    const auto plain = scene.active().snapshot().value();
    CHECK(plain.instance != independent.instance && scene.preparations == 2);
    scene.apply(workspace("8, mode: brief", {}, "plain"), ChangeKind::Restart);
    const auto ordinary = scene.active().snapshot().value();
    CHECK(ordinary.instance == plain.instance && ordinary.epoch > plain.epoch);
    scene.expect(8, {});
    scene.close();
}

/** @brief 计划取出后依赖消失，过期的动作可恢复地失败，不做准备或修改运行记录。 */
void outdatedPlan()
{
    TraceKernel scene;
    auto extra = scene.provideExtra();
    const auto target = [&](const std::string& count) {
        auto source = parseConfiguration(workspace(count, ", inject: [extra/v1]")).value();
        return std::make_shared<const ValidatedCandidate>(
            scene.driver->configurationDefinitions()->validate(std::move(source)).value());
    };
    auto initial = target("4"), updated = target("8");
    auto add = scene.driver->plan(*initial).value().at(0);
    CHECK(scene.settle(scene.driver->apply(add, initial, 1)).outcome == StepOutcome::Applied);
    auto plan = scene.driver->plan(*updated).value().at(0);
    CHECK(plan.kind == ChangeKind::InPlace);
    scene.retire(extra);
    CHECK(scene.driver->snapshot().value().at(0).state == InstanceState::Pending);
    CHECK(scene.driver->plan(*updated).value().at(0).kind == ChangeKind::Restart);
    const auto rejected = scene.settle(scene.driver->apply(plan, updated, 2));
    CHECK(rejected.outcome == StepOutcome::Failed && rejected.safeToContinue);
    CHECK(rejected.error && rejected.error->code == ErrorCode::ConfigConflict && scene.preparations == 0);
    auto restored = scene.provideExtra();
    scene.expect(4, {});
    auto retry = scene.driver->plan(*updated).value().at(0);
    CHECK(retry.kind == ChangeKind::InPlace);
    CHECK(scene.settle(scene.driver->apply(retry, updated, 3)).outcome == StepOutcome::Applied);
    scene.expect(8, {});
    CHECK(scene.settle(scene.driver->close()).quiescent);
    scene.retire(restored);
    scene.closeKernel();
}

/** @brief 父依赖恢复只重挂子项最后生效的配置。显式重试才能应用曾准备失败的目标。 */
void dependencyRecovery()
{
    Scene scene;
    auto extra = scene.provideExtra();
    const auto tree = [](const std::string& count) {
        return "formatVersion: 1\nplugins: [{id: r, plugin: parent, children: "
               "[{id: c, plugin: trace, config: {maxRecords: " + count + "}}]}]\n";
    };
    scene.apply(tree("512"), ChangeKind::Add);
    scene.apply(tree("4"), ChangeKind::NoOp);
    const auto previous = scene.driver->snapshot().value().at(1);
    scene.onPrepare = rejectPreparation;
    const auto failed = scene.apply(tree("8"), ChangeKind::NoOp, PlanOutcome::Failed);
    CHECK(failed.entries.at(1).operation.kind == ChangeKind::InPlace);
    scene.onPrepare = {};
    scene.retire(extra);
    CHECK(scene.driver->snapshot().value().at(1).waitingForParent);
    auto restored = scene.provideExtra();
    const auto current = scene.driver->snapshot().value().at(1);
    CHECK(current.instance != previous.instance && current.configuration.config == R"({"maxRecords":4})");
    const auto last = scene.session->snapshot().value().latestPlan;
    CHECK(scene.preparations == 2 && last && last->revision == failed.revision && last->outcome == PlanOutcome::Failed);
    scene.expect(4, {});
    const auto retry = scene.apply(tree("8"), ChangeKind::NoOp);
    CHECK(retry.entries.at(1).operation.kind == ChangeKind::InPlace && scene.preparations == 3);
    scene.expect(8, {});
    scene.retire(restored);
    scene.close();
}

/** @brief 真正占用并停止旧工厂，在候选激活失败后由原位更新过的输入恢复运行映射。 */
void recovery()
{
    Scene scene;
    scene.apply(workspace("512"), ChangeKind::Add);
    const auto updated = scene.apply(workspace("4"), ChangeKind::InPlace);
    const auto old = scene.active().snapshot().value();
    auto scope = scene.kernel->reserveReplacement({scene.runtime.id()}).value();
    const auto input = scope.inputs().value().at(0);
    CHECK(input.instance == old.instance && input.revision == old.revision && input.config == R"({"maxRecords":4})");
    Runtime candidate([](Context) { return failedTask(makeError(ErrorCode::ActivationFailed, "candidate failed")); },
                      {}, scene.runtime.outputs());
    scope.prepareDefinitions({{scene.runtime.id(), candidate}}).value();
    CHECK(scene.settle(scope.stop()).quiescent);
    auto failed = scope.stage(candidate, input.config).value();
    scene.scheduler->runUntilIdle().value();
    CHECK(failed.ready().isReady() && !failed.ready().tryResult()->hasValue());
    CHECK(scene.settle(scope.discard()).quiescent);
    auto restored = scope.stage(scene.runtime, input.config).value();
    scene.scheduler->runUntilIdle().value();
    const auto replacement = restored.snapshot().value().instance;
    scope.prepareCommit(ReplacementCommitMode::Recovery).value();
    auto target = scene.session->snapshot().value().coordinator.desired;
    auto prepared = plugin_runtime::loader::detail::ConfigurationCommitAccess::prepare(
        *scene.session, *scene.driver, scope, scene.driver->configurationDefinitions(), target,
        {{"r", old.instance, replacement}}, updated.revision).value();
    CHECK(prepared.ready() && !prepared.accepted());
    scope.commitPrepared().value();
    prepared.publish();
    prepared.finish(scope.release()).value();
    scene.scheduler->runUntilIdle().value();
    CHECK(scene.active().snapshot().value().instance == replacement && replacement != old.instance);
    const auto state = scene.session->snapshot().value();
    CHECK(state.coordinator.desiredRevision == updated.revision && state.store.dirty && !state.store.persistedRevision);
    scene.expect(4, {});

    const auto next = scene.apply(workspace("8"), ChangeKind::InPlace);
    CHECK(scene.active().snapshot().value().instance == replacement);
    const auto disabling = scene.session->setEnabled("r", false, next.revision).value();
    // 文档已禁用，真正的移除还没排到。预览仍需展示这次 Disable。
    const auto desired = scene.session->snapshot().value().coordinator.desired;
    const auto preview = scene.session->preview(desired->source().normalizedYaml()).value();
    CHECK(!preview.changes().desiredChanged && preview.changes().entries.at(0).kind == ChangeKind::Disable);
    const auto disabled = scene.settle(disabling.settled);
    CHECK(disabled.outcome == PlanOutcome::Applied && scene.events.snapshot().value().liveListeners == 0);
    const auto enabled = scene.settle(scene.session->setEnabled("r", true, disabled.revision).value().settled);
    CHECK(enabled.outcome == PlanOutcome::Applied && scene.active().snapshot().value().instance != replacement);
    scene.expect(8, {});
    scene.close();
}
} // namespace

/** @brief 每个场景由独立 CTest 用例运行。 */
int main(int argc, char** argv)
{
    try {
        CHECK(argc == 2);
        const std::string name = argv[1];
        if (name == "trace")
            trace();
        else if (name == "save")
            saving();
        else if (name == "fallback")
            fallback();
        else if (name == "dependency") {
            outdatedPlan();
            dependencyRecovery();
        } else if (name == "recovery")
            recovery();
        else
            return EXIT_FAILURE;
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
