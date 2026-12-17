/** @file definitions.cpp
 * @brief 用真实目录、Kernel/Session 验证定义来源；协议替身仅注入预检重入。
 */
#include <plugin_runtime/loader/kernel_driver.hpp>
#include <plugin_runtime/loader/session.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>
using namespace plugin_runtime;
using namespace plugin_runtime::loader;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)
/** @brief 记录配置写入次数，用于识别被拒绝的请求是否误改持久状态。 */
struct Writer : IConfigurationWriter {
    ConfigurationFileSnapshot disk{{"memory/definitions.yaml", false, {}}, {}};
    int calls = 0;
    /** @brief 核对目标路径并回传规范化配置，供保存结果与期望修订对照。 */
    Task<ConfigurationFileCommit> commit(std::shared_ptr<const ValidatedCandidate> target,
                                         ConfigurationFileVersion expected) override
    {
        CHECK(expected.path == disk.version.path);
        ++calls;
        disk = {{expected.path, true, std::string(64, 'a')}, target->source().normalizedYaml()};
        Promise<ConfigurationFileCommit> result;
        result.resolve({FileCommitOutcome::Committed, disk, {}});
        return result.task();
    }
};
/** @brief 只改变配置值，保持条目和插件标识固定。 */
std::string text(const char* value = "old")
{
    return std::string("formatVersion: 1\nplugins: [{id: item, plugin: p, config: ") + value + "}]\n";
}
/** @brief 在同一内核中分别记录校验次数与真正的激活次数。 */
struct Scene {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(scheduler);
    std::shared_ptr<Writer> writer = std::make_shared<Writer>();
    int activations = 0, schemas = 0;
    Runtime runtime = kernel
                          ->registerPlugin("p",
                                           [this](Context) {
                                               ++activations;
                                               return completedTask();
                                           })
                          .value();
    /** @brief 每次创建独立的定义目录，即使校验规则相同也具有不同身份。 */
    std::shared_ptr<const ConfigurationDefinitions> table(const std::string& accept = "old")
    {
        return ConfigurationDefinitions::create(
                   {{{"p",
                      {},
                      [this, accept](const std::string& value) {
                          ++schemas;
                          return value == '"' + accept + '"'
                                     ? Result<void>::success()
                                     : Result<void>::failure(makeError(ErrorCode::ConfigInvalid, "schema mismatch"));
                      }},
                     runtime}})
            .value();
    }
    /** @brief 按确定的调度顺序推进所有就绪工作。 */
    void run() { scheduler->runUntilIdle(30000).value(); }
    /** @brief 确认测试内核没有未清理的实例。 */
    void close()
    {
        auto closed = kernel->close();
        run();
        CHECK(closed.tryResult()->value().quiescent);
    }
};
/** @brief 无实例协议替身，只注入目录身份变化；不用于声称业务已重建或已升级。 */
struct ProtocolDriver : IConfiguredReconcileDriver {
    std::shared_ptr<const ConfigurationDefinitions> current;
    std::function<void()> onPreflight;
    mutable std::function<void()> onRead;
    mutable std::function<void()> onSnapshot;
    int preflights = 0;
    /** @brief 允许在读目录时重入一次，以复核返回值和会话寿命。 */
    std::shared_ptr<const ConfigurationDefinitions> configurationDefinitions() const override
    {
        auto hook = std::exchange(onRead, {});
        if (hook)
            hook();
        return current;
    }
    /** @brief 只在检查入口执行一次目录变更钩子，记录预检是否被调用。 */
    Result<void> preflight(const ValidatedCandidate&, const ReconcileIntent&) override
    {
        ++preflights;
        auto hook = std::exchange(onPreflight, {});
        if (hook)
            hook();
        return Result<void>::success();
    }
    /** @brief 预览和执行均先预检，再以空计划隔离实际运行时动作。 */
    Result<std::vector<EntryOperation>> plan(const ValidatedCandidate& target, const ReconcileIntent& intent) override
    {
        auto checked = preflight(target, intent);
        if (!checked.hasValue())
            return Result<std::vector<EntryOperation>>::failure(checked.error());
        return Result<std::vector<EntryOperation>>::success({});
    }
    /** @brief 同步结算驱动回执，不创建业务实例。 */
    Task<StepReport> apply(EntryOperation, std::shared_ptr<const ValidatedCandidate>, std::uint64_t) override
    {
        Promise<StepReport> result;
        result.resolve({});
        return result.task();
    }
    /** @brief 在读取运行快照时注入一次目录更换或会话关闭。 */
    Result<std::vector<RunningEntry>> snapshot() const override
    {
        auto hook = std::exchange(onSnapshot, {});
        if (hook)
            hook();
        return Result<std::vector<RunningEntry>>::success({});
    }
    /** @brief 协议替身不拥有实例，关闭时可立即报告静止。 */
    Task<CleanupReport> close() override
    {
        Promise<CleanupReport> result;
        result.resolve({true, {}});
        return result.task();
    }
};
/** @brief 候选复制保留定义身份，同内容的新目录不能接收旧候选。 */
void basic()
{
    Scene s;
    auto view = s.table();
    CHECK(s.schemas == 0 && s.activations == 0 && view->plugins() == std::vector<std::string>{"p"});
    CHECK(view->module("p").value().alias == "builtin" && !view->module("missing").hasValue());
    auto candidate = view->validate(parseConfiguration(text()).value()).value();
    CHECK(candidate.hasDefinitionIdentity() && view->owns(candidate) && s.schemas == 1 && s.activations == 0);
    auto other = s.table();
    CHECK(!other->owns(candidate));
    auto plain = validateCandidate(parseConfiguration(text()).value(),
                                   {{"p", {}, [](const std::string&) { return Result<void>::success(); }}})
                     .value();
    CHECK(!plain.hasDefinitionIdentity() && !view->owns(plain));
    auto copied = candidate;
    CHECK(view->owns(copied));
    auto source = parseConfiguration(text()).value();
    auto moved = std::move(source);
    CHECK(!view->validate(std::move(source)).hasValue());
    s.close();
}
/** @brief 拒绝缺失或重复声明、失效运行定义和外部内核的目录。 */
void invalid()
{
    Scene s;
    auto schema = [](const std::string&) { return Result<void>::success(); };
    CHECK(!ConfigurationDefinitions::create({{{"p", {}, {}}, s.runtime}}).hasValue());
    CHECK(
        !ConfigurationDefinitions::create({{{"p", {}, schema}, s.runtime}, {{"p", {}, schema}, s.runtime}}).hasValue());
    ConfiguredPlugin policy{{"p", {}, schema}, s.runtime};
    policy.inPlaceFields = {""};
    CHECK(!ConfigurationDefinitions::create({policy}).hasValue());
    policy.inPlaceFields = {"capacity", "other", "capacity"};
    CHECK(!ConfigurationDefinitions::create({policy}).hasValue());
    CHECK(!ConfigurationDefinitions::create({{{"p", {}, schema, {"builtin", "wrong.json"}}, s.runtime}}).hasValue());
    auto moved = s.runtime;
    auto valid = std::move(moved);
    CHECK(!ConfigurationDefinitions::create({{{"p", {}, schema}, moved}}).hasValue());
    auto definitions = s.table();
    bool rejected = false;
    auto foreign = std::make_shared<Kernel>(s.scheduler);
    try {
        auto driver = KernelReconcileDriver::configured(s.scheduler, foreign, definitions);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    CHECK(rejected);
    auto done = foreign->close();
    s.run();
    CHECK(done.tryResult()->value().quiescent);
    s.close();
}
/** @brief 配置声明必须覆盖运行定义要求的服务版本及能力。 */
void contracts()
{
    Scene s;
    auto schema = [](const std::string&) { return Result<void>::success(); };
    Runtime required([](Context) { return completedTask(); }, {ServiceRequirement::of<int>({"dep"}, 2, {"read"})});
    CHECK(!ConfigurationDefinitions::create({{{"p", {}, schema}, required}}).hasValue());
    CHECK(!ConfigurationDefinitions::create({{{"p", {{"dep", 1, 1, {"read"}}}, schema}, required}}).hasValue());
    CHECK(!ConfigurationDefinitions::create({{{"p", {{"dep", 1, 2, {}}}, schema}, required}}).hasValue());
    CHECK(!ConfigurationDefinitions::create({{{"p", {{"unknown", 1, 0, {}}}, schema}, s.runtime}}).hasValue());
    CHECK(ConfigurationDefinitions::create({{{"p", {{"dep", 1, 3, {"read", "more"}}}, schema}, required}}).hasValue());
    auto extra = ServiceRequirement::of<int>({"extra"}, 1, {"write"});
    CHECK(ConfigurationDefinitions::create({{{"p", {{"extra", 1, 1, {"write"}}}, schema}, s.runtime, {extra}}})
              .hasValue());
    CHECK(!ConfigurationDefinitions::create({{{"p", {}, schema}, s.runtime, {extra, extra}}}).hasValue());
    s.close();
}
/** @brief 驱动在规划或激活前拒绝其他目录生成的候选。 */
void driver()
{
    Scene s;
    auto old = s.table(), next = s.table("new");
    auto target = old->validate(parseConfiguration(text()).value()).value();
    auto current = KernelReconcileDriver::configured(s.scheduler, s.kernel, next);
    CHECK(current->configurationDefinitions() == next &&
          current->preflight(target).error().code == ErrorCode::ConfigConflict);
    CHECK(!current->plan(target).hasValue() &&
          !current->apply({"item", ChangeKind::Add}, std::make_shared<const ValidatedCandidate>(target), 1)
               .tryResult()
               ->hasValue());
    CHECK(s.kernel->snapshot().value().instances.empty() && s.activations == 0);
    auto valid = next->validate(parseConfiguration(text("new")).value()).value();
    CHECK(current->preflight(valid).hasValue());
    auto closed = current->close();
    s.run();
    CHECK(closed.tryResult()->value().quiescent);
    s.close();
}
/** @brief 沿用同一目录完成预览、提交、增设实例、停用和保存。 */
void session()
{
    Scene s;
    auto table = s.table();
    auto driver = KernelReconcileDriver::configured(s.scheduler, s.kernel, table);
    ConfigurationSession session(s.scheduler, driver, s.writer, s.writer->disk);
    auto draft = session.preview(text()).value();
    CHECK(table->owns(draft.candidate()) && s.activations == 0);
    auto accepted = session.apply(draft).value();
    s.run();
    CHECK(accepted.settled.tryResult()->value().outcome == PlanOutcome::Applied && s.activations == 1);
    CHECK(session.registeredPlugins().value() == std::vector<std::string>{"p"});
    session.addInstance("second", "p", "old", 1).value();
    s.run();
    CHECK(s.activations == 2);
    session.setEnabled("item", false, 2).value();
    s.run();
    auto saved = session.save(3).value();
    s.run();
    CHECK(saved.tryResult()->hasValue());
    auto done = session.close();
    s.run();
    CHECK(done.tryResult()->hasValue() && s.writer->calls == 1);
    s.close();
}
/** @brief 撤下再恢复安装包时，保留业务配置和无关实例的运行代。 */
void installedAvailability()
{
    Scene s;
    auto driver = KernelReconcileDriver::configured(s.scheduler, s.kernel, s.table());
    ConfigurationSession session(s.scheduler, driver, s.writer, s.writer->disk);
    const PluginModule origin{"fixture.extension", "module.json"};
    const auto source = "formatVersion: 1\nmodules: {fixture.extension: {manifest: module.json}}\nplugins:\n"
                        "  - {id: existing, plugin: p, config: old}\n"
                        "  - {id: added, plugin: q, module: fixture.extension, config: {keep: 7}}\n";
    CHECK(driver->setPluginAvailability("q", origin, {}).hasValue());
    auto apply = [&] {
        auto accepted = session.apply(session.preview(source).value()).value();
        s.run();
        CHECK(accepted.settled.tryResult()->value().outcome == PlanOutcome::Applied);
        return session.snapshot().value().coordinator.running.size();
    };
    CHECK(apply() == 1);
    auto stale = session.preview(source).value();
    auto runtime = s.kernel->registerPlugin("q", [](Context) { return completedTask(); }).value();
    ConfiguredPlugin restored{{"q", {}, [](const std::string&) { return Result<void>::success(); }, origin}, runtime};
    CHECK(driver->setPluginAvailability("q", origin, restored).hasValue());
    CHECK(!session.apply(stale).hasValue());
    CHECK(apply() == 2);
    CHECK(driver->setPluginAvailability("q", origin, {}).hasValue());
    CHECK(apply() == 1);
    const auto& wanted = session.snapshot().value().coordinator.desired->source().structure().entries().at("added");
    CHECK(!wanted.disabled && wanted.config == "{\"keep\":7}");
    CHECK(driver->setPluginAvailability("q", origin, restored).hasValue());
    CHECK(apply() == 2 && s.activations == 1);
    auto closed = session.close();
    s.run();
    CHECK(closed.tryResult()->hasValue());
    s.close();
}
/** @brief 不能用无目录驱动创建会话，独立校验的候选也不能进入已配置的真实驱动。 */
void constructors()
{
    Scene s;
    bool rejected = false;
    try {
        KernelReconcileDriver::configured(s.scheduler, s.kernel, {});
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    CHECK(rejected);
    auto missing = std::make_shared<ProtocolDriver>();
    rejected = false;
    try {
        ConfigurationSession invalid(s.scheduler, missing, s.writer, s.writer->disk);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    CHECK(rejected);
    auto plain = validateCandidate(parseConfiguration(text()).value(),
                                   {{"p", {}, [](const std::string&) { return Result<void>::success(); }}}).value();
    ConfigurationCoordinator coordinator(s.scheduler, missing);
    CHECK(coordinator.accept(plain, 0).error().code == ErrorCode::ConfigConflict && missing->preflights == 0);
    auto driver = KernelReconcileDriver::configured(s.scheduler, s.kernel, s.table());
    CHECK(driver->preflight(plain).error().code == ErrorCode::ConfigConflict && s.activations == 0);
    auto stopped = coordinator.close();
    auto done = driver->close();
    s.run();
    CHECK(stopped.tryResult()->value().quiescent && done.tryResult()->value().quiescent);
    s.close();
}
/** @brief 协调器在预检前后均复核目录身份，拒绝失效目标后允许重新提交。 */
void coordinator(bool change)
{
    Scene s;
    auto old = s.table(), next = s.table("new");
    auto driver = std::make_shared<ProtocolDriver>();
    driver->current = change ? old : next;
    ConfigurationCoordinator coordinator(s.scheduler, driver);
    auto target = old->validate(parseConfiguration(text()).value()).value();
    if (change)
        driver->onPreflight = [&] { driver->current = next; };
    CHECK(coordinator.accept(target, 0).error().code == ErrorCode::ConfigConflict &&
          coordinator.snapshot().value().desiredRevision == 0);
    CHECK(driver->preflights == (change ? 1 : 0));
    auto valid = next->validate(parseConfiguration(text("new")).value()).value();
    auto accepted = coordinator.accept(std::move(valid), 0).value();
    s.run();
    CHECK(accepted.settled.tryResult()->value().outcome == PlanOutcome::Applied);
    auto done = coordinator.close();
    s.run();
    CHECK(done.tryResult()->value().quiescent);
    s.close();
}
/** @brief 目录在预览或提交前变化时，旧草稿不得占用修订或触发保存。 */
void staleDraft(bool duringPreview)
{
    Scene s;
    auto driver = std::make_shared<ProtocolDriver>();
    auto next = s.table("new");
    if (duringPreview) {
        driver->current = ConfigurationDefinitions::create({{{"p",
                                                              {},
                                                              [&](const std::string&) {
                                                                  driver->current = next;
                                                                  return Result<void>::success();
                                                              }},
                                                             s.runtime}})
                              .value();
    } else
        driver->current = s.table();
    ConfigurationSession session(s.scheduler, driver, s.writer, s.writer->disk);
    if (duringPreview) {
        CHECK(!session.preview(text()).hasValue());
        driver->current = s.table();
        driver->onPreflight = [&] { driver->current = next; };
        CHECK(session.preview(text()).error().code == ErrorCode::ConfigConflict && !driver->onPreflight);
    } else {
        auto draft = session.preview(text()).value();
        driver->current = next;
        CHECK(session.apply(draft).error().code == ErrorCode::ConfigConflict);
    }
    const auto state = session.snapshot().value();
    CHECK(state.coordinator.desiredRevision == 0 && !state.coordinator.desired && s.writer->calls == 0);
    auto done = session.close();
    s.run();
    CHECK(done.tryResult()->hasValue());
    s.close();
}
/** @brief 候选保留来源身份，不能延长目录与校验回调的寿命。 */
void lifetime()
{
    std::weak_ptr<int> lifetime;
    std::shared_ptr<const ConfigurationDefinitions> table;
    {
        auto value = std::make_shared<int>(7);
        lifetime = value;
        Runtime runtime([value](Context) { return completedTask(); });
        table = ConfigurationDefinitions::create({{{"p",
                                                    {},
                                                    [&](const std::string&) {
                                                        table.reset();
                                                        CHECK(!lifetime.expired());
                                                        return Result<void>::success();
                                                    }},
                                                   runtime}})
                    .value();
    }
    auto candidate = table->validate(parseConfiguration(text()).value()).value();
    CHECK(!table && lifetime.expired() && candidate.hasDefinitionIdentity());
}
/** @brief 读取插件列表时重入销毁会话，已开始的读取仍能返回稳定值。 */
void readReentry()
{
    Scene s;
    auto driver = std::make_shared<ProtocolDriver>();
    driver->current = s.table();
    auto session = std::make_unique<ConfigurationSession>(s.scheduler, driver, s.writer, s.writer->disk);
    std::optional<Task<void>> closed;
    driver->onRead = [&] {
        closed = session->close();
        session.reset();
    };
    auto names = session->registeredPlugins();
    s.run();
    CHECK(names.value() == std::vector<std::string>{"p"} && !session && closed->tryResult()->hasValue());
    s.close();
}
/** @brief 读取快照期间关闭会话或更换目录时，预览必须失效。 */
void snapshotReentry(bool close)
{
    Scene s;
    auto driver = std::make_shared<ProtocolDriver>();
    driver->current = s.table();
    auto next = s.table("new");
    ConfigurationSession session(s.scheduler, driver, s.writer, s.writer->disk);
    std::optional<Task<void>> closed;
    driver->onSnapshot = [&] {
        if (close)
            closed = session.close();
        else
            driver->current = next;
    };
    CHECK(!session.preview(text()).hasValue());
    CHECK(session.snapshot().value().coordinator.desiredRevision == 0 && s.writer->calls == 0);
    if (!close)
        closed = session.close();
    s.run();
    CHECK(closed->tryResult()->hasValue());
    s.close();
}
/** @brief 目录访问抛错时保留原修订并允许正常关闭。 */
void getterFailure()
{
    Scene s;
    auto driver = std::make_shared<ProtocolDriver>();
    driver->current = s.table();
    ConfigurationSession session(s.scheduler, driver, s.writer, s.writer->disk);
    auto fail = [&] { driver->onRead = [] { throw std::runtime_error("definition source failed"); }; };
    fail();
    CHECK(!session.preview(text()).hasValue());
    fail();
    CHECK(!session.registeredPlugins().hasValue());
    fail();
    CHECK(!session.addInstance("new", "p", "old", 0).hasValue());
    CHECK(session.snapshot().value().coordinator.desiredRevision == 0 && s.writer->calls == 0);
    auto done = session.close();
    s.run();
    CHECK(done.tryResult()->hasValue());
    s.close();
}
/** @brief 按 CTest 场景名执行单项定义校验并报告失败原因。 */
int main(int argc, char** argv)
{
    try {
        CHECK(argc == 2);
        const std::string name = argv[1];
        if (name == "basic")
            basic();
        else if (name == "invalid")
            invalid();
        else if (name == "contracts")
            contracts();
        else if (name == "driver")
            driver();
        else if (name == "session")
            session();
        else if (name == "constructors")
            constructors();
        else if (name == "installed_availability")
            installedAvailability();
        else if (name == "foreign")
            coordinator(false);
        else if (name == "reentry")
            coordinator(true);
        else if (name == "draft")
            staleDraft(false);
        else if (name == "schema_reentry")
            staleDraft(true);
        else if (name == "lifetime")
            lifetime();
        else if (name == "read_reentry")
            readReentry();
        else if (name == "snapshot_reentry")
            snapshotReentry(false);
        else if (name == "snapshot_close")
            snapshotReentry(true);
        else if (name == "getter_failure")
            getterFailure();
        else
            throw std::runtime_error("unknown definitions case");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
