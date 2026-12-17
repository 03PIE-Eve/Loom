/** @file lifecycle.cpp
 * @brief 用真实内核的实例、依赖图和异步调用验证工作区生命周期协调服务。
 */
#include "lifecycle.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)
#include "continuity/document_work.hpp"

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::host;
using namespace plugin_runtime::testing::continuity;
using namespace std::chrono_literals;
const ServiceKey key{"mk.version"};
const LifecycleRequest update{Action::Update, "org.loom.test.lifecycle", std::string(64, 'b')};
const LifecycleRequest recover{Action::Recover, update.moduleId, {}};

/** @brief 核验失败原因，避免把任意拒绝当成正确的准入结果。 */
template <class T> bool rejected(const Result<T>& result, ErrorCode code)
{
    return !result.hasValue() && result.error().code == code;
}

/** @brief 索引使用内存快照，更新任务由测试显式结算，故障后的恢复实际重挂旧定义。 */
struct Scene {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(scheduler);
    LifecycleService::Clock::time_point now{};
    PluginSnapshot catalog;
    int activations = 0, reads = 0, starts = 0, cancels = 0;
    Promise<void> transaction;
    Runtime provider = kernel->registerPlugin("source", [this](Context context) {
        context.provide(key, std::make_shared<int>(++activations)).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>(key)}).value();
    Instance current = kernel->mount(provider).value();
    LifecycleService service{kernel, scheduler, [this](const std::string&) {
        ++reads;
        return Result<PluginSnapshot>::success(catalog);
    }, [this] { return now; }};
    LifecycleService::Start start = [this](const OperationPreview& preview) {
        ++starts;
        if (preview.request.action == Action::Recover) {
            current = kernel->remount(current).value();
            return Result<Execution>::success({current.ready(), {}});
        }
        transaction = Promise<void>();
        return Result<Execution>::success({transaction.task(), [this] {
            ++cancels;
            return Result<void>::success();
        }});
    };

    /** @brief 建立与真实运行定义关联的已装记录。 */
    Scene()
    {
        wait(current.ready());
        catalog.moduleId = update.moduleId;
        catalog.pluginId = "source";
        catalog.installedHash = std::string(64, 'a');
        catalog.installedVersion = "1.0.0";
        catalog.runningVersion = catalog.installedVersion;
        catalog.runtime = provider.id();
        catalog.generation = GenerationId{1};
        catalog.revision = 7;
        catalog.installation = Installation::Installed;
        catalog.enablement = Enablement::Enabled;
        catalog.resources = ResourceState::Resident;
    }

    /** @brief 只推进 Core 队列，生命周期服务由用例显式推进。 */
    template <class T> typename Task<T>::Snapshot wait(const Task<T>& task)
    {
        scheduler->runUntilIdle().value();
        auto result = task.tryResult();
        CHECK(result && result->hasValue());
        return result;
    }

    /** @brief 核对终态诊断和重新获取的完成信号一致。 */
    void failed(OperationId id, Phase phase, ErrorCode code) const
    {
        const auto value = service.observe(id).value();
        CHECK(value.id == id && value.phase == phase && value.error && value.error->code == code);
        const auto result = service.completion(id).value().tryResult();
        CHECK(result && rejected(*result, code));
    }

    /** @brief 关闭内核并检查测试没有遗留生命周期占用和服务。 */
    void close()
    {
        CHECK(wait(kernel->close())->value().quiescent);
        CHECK(kernel->replacements().value().empty() && kernel->services().snapshot().value().empty());
        scheduler->close();
    }
};

/** @brief 同模块双实例、动态子树和未声明的真实消费者都进入预览；普通导出独立进行。 */
void previewGraph()
{
    Scene scene;
    auto& kernel = *scene.kernel;
    auto work = DocumentWork::start(kernel, [&](const auto& task) { return scene.wait(task); });
    const auto realm = kernel.services().createRealm().value();
    const auto second = kernel.mount(scene.provider, {}, RealmMap{}.isolate(key.name, realm).value()).value();
    const auto owner = scene.wait(scene.current.whenActiveAfter())->value();
    const auto child = owner.inject(Runtime([](Context) { return completedTask(); })).value();
    scene.wait(child.ready());
    const auto bridge = kernel.registerPlugin("bridge", [](Context context) {
        readDraft(context);
        context.consume<int>(key).value();
        return completedTask();
    }, {ServiceRequirement::of<Document>(documentKey)}).value();
    const auto consumer = kernel.mount(bridge).value();
    const auto context = scene.wait(consumer.whenActiveAfter())->value();
    const auto evaluations = kernel.services().dependencyEvaluationCount().value();
    const auto before = kernel.services().snapshot().value();
    const auto plan = scene.service.preview(update).value();
    CHECK(!plan.waiting && plan.affected.size() == 4);
    for (const auto& instance : {scene.current, second, child, consumer}) {
        const auto state = instance.snapshot().value();
        CHECK(std::any_of(plan.affected.begin(), plan.affected.end(), [&](const auto& member) {
            return member.instance == state.instance && member.epoch == state.epoch && member.runtime == state.runtime;
        }));
    }
    CHECK(scene.starts == 0 && scene.activations == 2 && scene.scheduler->pending() == 0);
    CHECK(kernel.replacements().value().empty() && kernel.services().dependencyEvaluationCount().value() == evaluations);
    const auto after = kernel.services().snapshot().value();
    CHECK(std::equal(before.begin(), before.end(), after.begin(), after.end(), [](const auto& a, const auto& b) {
        return a.id == b.id && a.state == b.state && a.activeCalls == b.activeCalls &&
               a.committedLeases == b.committedLeases;
    }));
    work.edit();

    // 同一文档上，只有桥接消费者自己的调用才需要阻塞增强功能换版。
    Promise<void> finished;
    const auto own = context.consume<Document>(documentKey).value().invoke([&](Document&) { return finished.task(); });
    CHECK(scene.service.preview(update).value().waiting);
    CHECK(finished.resolve());
    scene.wait(own);
    CHECK(!scene.service.preview(update).value().waiting);
    work.edit();
    CHECK(work.finish.resolve());
    scene.wait(work.job);
    scene.close();
}

/** @brief 真实在途调用超过两分钟时只能结束等待，不得取消旧服务或占用替换范围。 */
void timeout()
{
    Scene scene;
    Promise<void> finished;
    const auto ref = scene.kernel->services().find<int>(key).value();
    const auto pending = ref.invoke([&](int&) { return finished.task(); });
    const auto plan = scene.service.preview(update).value();
    CHECK(plan.waiting);
    const auto id = scene.service.submit(plan, scene.start).value();
    const auto done = scene.service.completion(id).value();
    scene.now += 119s;
    scene.service.advance().value();
    CHECK(scene.service.observe(id).value().phase == Phase::Waiting && !done.isReady());
    scene.now += 1s;
    scene.service.advance().value();
    scene.failed(id, Phase::TimedOut, ErrorCode::CleanupTimeout);
    CHECK(done.isReady() && !pending.isReady() && scene.starts == 0 && scene.cancels == 0);
    CHECK(scene.kernel->replacements().value().empty());
    CHECK(ref.withService([](int& value) { CHECK(value == 1); }).hasValue());
    CHECK(finished.resolve());
    scene.wait(pending);
    CHECK(!scene.service.preview(update).value().waiting);
    scene.close();
}

/** @brief 确认值、配置修订、真实依赖范围任一变化，都必须在启动事务前重新审阅。 */
void reconfirm()
{
    Scene scene;
    auto& service = scene.service;
    CHECK(rejected(service.preview({Action::Update, update.moduleId, {}}), ErrorCode::InvalidArgument));
    const auto plan = service.preview(update).value();
    auto changed = plan;
    changed.affected.clear();
    CHECK(rejected(service.submit(changed, scene.start), ErrorCode::ConfigConflict));
    changed = plan;
    changed.before.generation = GenerationId{2};
    CHECK(rejected(service.submit(changed, scene.start), ErrorCode::ConfigConflict));
    changed = plan;
    changed.before.installedHash = update.candidateHash;
    CHECK(rejected(service.submit(changed, scene.start), ErrorCode::ConfigConflict));
    scene.catalog.missingFile = true;
    CHECK(rejected(service.submit(plan, scene.start), ErrorCode::ConfigConflict));
    scene.catalog.missingFile = false;
    ++scene.catalog.revision;
    CHECK(rejected(service.submit(plan, scene.start), ErrorCode::ConfigConflict));
    const auto fresh = service.preview(update).value();
    scene.wait(scene.current.update("edited", scene.current.snapshot().value().revision).value().target);
    CHECK(rejected(service.submit(fresh, scene.start), ErrorCode::ConfigConflict));

    scene.catalog.busy = true;
    const auto id = service.submit(service.preview(update).value(), scene.start).value();
    service.advance().value();
    CHECK(service.observe(id).value().phase == Phase::Waiting);
    const auto reader = scene.kernel->registerPlugin("late", [](Context) {
        return completedTask();
    }, {ServiceRequirement::of<int>(key)}).value();
    scene.wait(scene.kernel->mount(reader).value().ready());
    scene.catalog.busy = false;
    service.advance().value();
    scene.failed(id, Phase::Failed, ErrorCode::ConfigConflict);
    CHECK(scene.starts == 0 && service.preview(update).value().affected.size() == 2);
    scene.close();
}

/** @brief 等待期取消立即完成，执行期取消仅转交意图，最终状态以底层回执为准。 */
void cancellation()
{
    Scene scene;
    auto& service = scene.service;
    scene.catalog.busy = true;
    const auto plan = service.preview(update).value();
    const auto queued = service.submit(plan, scene.start).value();
    CHECK(rejected(service.submit(plan, scene.start), ErrorCode::ConfigConflict));
    service.cancel(queued).value();
    scene.failed(queued, Phase::Cancelled, ErrorCode::OperationCancelled);
    CHECK(scene.starts == 0 && scene.cancels == 0);

    const auto active = service.submit(plan, scene.start).value();
    const auto done = service.completion(active).value();
    scene.catalog.busy = false;
    service.advance().value();
    service.cancel(active).value();
    scene.now += 121s;
    service.advance().value();
    CHECK(scene.starts == 1 && scene.cancels == 1 && !done.isReady());
    CHECK(service.observe(active).value().phase == Phase::Executing);
    CHECK(scene.transaction.reject(makeError(ErrorCode::OperationCancelled, "cancelled by operation")));
    service.advance().value();
    CHECK(done.isReady() && rejected(*done.tryResult(), ErrorCode::OperationCancelled));
    scene.failed(active, Phase::Cancelled, ErrorCode::OperationCancelled);
    scene.close();
}

/** @brief 已关停实例的事务失败后须以新恢复预览重挂，完成后旧引用仍然失效。 */
void restore()
{
    Scene scene;
    auto& service = scene.service;
    const auto ref = scene.kernel->services().find<int>(key).value();
    const auto original = scene.current.snapshot().value();
    const auto plan = service.preview(update).value();
    CHECK(rejected(service.submit(plan, {}), ErrorCode::InvalidArgument));
    const auto id = service.submit(plan, scene.start).value();
    service.advance().value();
    CHECK(scene.wait(scene.current.stop())->value().quiescent);
    scene.catalog.runningVersion.reset();
    CHECK(scene.transaction.reject(makeError(ErrorCode::ActivationFailed, "candidate failed")));
    service.advance().value();
    scene.failed(id, Phase::Failed, ErrorCode::ActivationFailed);
    const auto old = service.preview(recover).value();
    CHECK(old.affected.empty() && !old.before.runningVersion);
    ++scene.catalog.revision;
    CHECK(rejected(service.submit(old, scene.start), ErrorCode::ConfigConflict));
    const auto retry = service.submit(service.preview(recover).value(), scene.start).value();
    const auto done = service.completion(retry).value();
    service.advance().value();
    CHECK(service.observe(retry).value().phase == Phase::Executing && !done.isReady());
    CHECK(rejected(service.cancel(retry), ErrorCode::ConfigConflict));
    scene.wait(scene.current.ready());
    service.advance().value();
    CHECK(done.isReady() && done.tryResult()->hasValue() && service.observe(retry).value().phase == Phase::Applied);
    CHECK(scene.current.snapshot().value().instance != original.instance && scene.starts == 2);
    CHECK(!ref.withService([](int&) {}).hasValue());
    CHECK(scene.kernel->services().find<int>(key).value().withService([](int& value) { CHECK(value == 2); }).hasValue());
    scene.failed(id, Phase::Failed, ErrorCode::ActivationFailed);
    scene.close();
}

/** @brief 只保留最近 128 条值回执。执行器拥有的下载目录和回调必须在结算前释放。 */
void history()
{
    Scene scene;
    auto& service = scene.service;
    const auto plan = service.preview(update).value();
    std::vector<OperationId> ids;
    for (int n = 0; n < 129; ++n) {
        auto owned = std::make_shared<int>(n);
        const auto weak = std::weak_ptr<int>{owned};
        auto id = service.submit(plan, [owned](const OperationPreview&) {
            return Result<Execution>::success({completedTask(), {}, [owned] { CHECK(*owned >= 0); }});
        }).value();
        owned.reset();
        CHECK(!weak.expired() && service.current() == id);
        auto state = scene.catalog;
        service.describe(state);
        CHECK(state.operation == id && state.busy && state.update == UpdateState::Waiting);
        service.advance().value();
        CHECK(weak.expired() && !service.current());
        CHECK(service.observe(id).value().request.action == Action::Update);
        ids.push_back(id);
    }
    CHECK(rejected(service.observe(ids.front()), ErrorCode::InvalidArgument));
    CHECK(rejected(service.completion(ids.front()), ErrorCode::InvalidArgument));
    for (auto it = ids.begin() + 1; it != ids.end(); ++it)
        CHECK(service.observe(*it).value().phase == Phase::Applied);
    scene.close();
}

/** @brief 非宿主线程所有读写入口都应在执行回调或改变队列之前返回错误。 */
void wrongThread()
{
    Scene scene;
    auto& service = scene.service;
    const auto plan = service.preview(update).value();
    const auto recovery = service.preview(recover).value();
    const auto id = service.submit(plan, scene.start).value();
    const int reads = scene.reads;
    bool refused = false;
    std::thread other([&] {
        constexpr auto code = ErrorCode::WrongThread;
        refused = rejected(service.inspect(update.moduleId), code) && rejected(service.preview(update), code) &&
                  rejected(service.submit(plan, scene.start), code) && rejected(service.submit(recovery, scene.start), code) &&
                  rejected(service.advance(), code) && rejected(service.observe(id), code) &&
                  rejected(service.cancel(id), code) && rejected(service.completion(id), code);
    });
    other.join();
    CHECK(refused && scene.reads == reads && scene.starts == 0);
    CHECK(service.observe(id).value().phase == Phase::Waiting);
    service.cancel(id).value();
    scene.close();
}
} // namespace

/** @brief 每个场景独立建核，报告首个不满足的运行约束。 */
int main()
{
    try {
        previewGraph();
        timeout();
        reconfirm();
        cancellation();
        restore();
        history();
        wrongThread();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
