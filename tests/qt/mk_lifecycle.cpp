/** @file mk_lifecycle.cpp
 * @brief 在隔离宿主验证真实 Qt 包的换代与普通文档连续性，使用专用临时目录和合成数据。
 */
#include "package_p.hpp"
#include "../../contracts/workbench/package_compatibility.hpp"
#include "../support/module_artifacts.hpp"
#include <plugin_runtime/extensions/qt_module.hpp>
#include <plugin_runtime/loader/kernel_driver.hpp>
#include <plugin_runtime/loader/qt_store.hpp>
#include <plugin_runtime/loader/session.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/replacement_operation.hpp>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)
#include "../host/continuity/document_work.hpp"
#include "../support/replacement_subtree.hpp"

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::loader;
using namespace plugin_runtime::module;
namespace files = plugin_runtime::testing::modules;
namespace continuity = plugin_runtime::testing::continuity;
constexpr auto id = "org.loom.test.lifecycle";

/** @brief 提取测试值，失败时保留原检查阶段和诊断。 */
template <class T> T take(Result<T> result)
{
    if (!result.hasValue())
        throw std::runtime_error(result.error().phase + " " + result.error().message);
    return std::move(result).value();
}

/** @brief 推进 Qt 事件和延迟销毁，支持调用方验证预期失败。 */
template <class T> auto settled(const Task<T>& task)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!task.isReady()) {
        CHECK(elapsed.elapsed() < 8000);
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    return task.tryResult();
}

/** @brief 在宿主线程等待成功回执，失败时报告来源。 */
template <class T> auto wait(const Task<T>& task)
{
    auto result = settled(task);
    if (!result->hasValue())
        throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

/** @brief 同时保留安装包身份和可写入工作区的相对清单路径。 */
struct Artifact {
    extensions::Package package;
    std::string locator;
    /** @brief 通过正常加载入口校验映像及其安装身份。 */
    Result<ModuleLoadReport> load() const
    {
        return extensions::loadQtExtension(package.manifestPath, package.moduleId, package.pluginId, package.sha256);
    }
};

/** @brief 热启动时按摘要解包，独立冷启动进程只复用已经安装的制品。 */
Artifact install(const QString& root, const QString& file, int version, bool cold)
{
    auto p = take(extensions::Catalog::preview(file));
    CHECK(p.kind == "business" && p.moduleId == id && p.pluginId == id && p.workbenchContract == MK_CONTRACT);
    CHECK(workbench::supportsWorkbenchContract(p, MK_CONTRACT));
    CHECK(!workbench::supportsWorkbenchContract(p, QString::number(p.workbenchContract.toInt() + 1)));
    CHECK(p.version == QString::number(version) + ".0.0");
    const auto relative = "artifacts/" + p.sha256;
    auto destination = root + "/" + relative;
    if (!cold) {
        CHECK(!QDir(destination).exists() && QDir().mkpath(destination));
        const auto actual = take(extensions::detail::unpack(file, destination));
        CHECK(actual.packageHash == p.packageHash && actual.sha256 == p.sha256);
        std::cout << "package=" << p.version.toStdString() << " archive=" << p.packageHash.toStdString()
                  << " dll=" << p.sha256.toStdString() << '\n';
    }
    p.manifestPath = destination + "/module.json";
    return {p, (relative + "/module.json").toStdString()};
}

/** @brief 测试索引只记录最后确认的摘要，用于检出配置保存和安装选择之间的中断。 */
void selectImage(const QString& root, const Artifact& image, bool fail = false)
{
    QSaveFile file(root + "/selected.sha256");
    CHECK(file.open(QIODevice::WriteOnly));
    CHECK(file.write(image.package.sha256.toLatin1()) == 64);
    if (fail)
        file.cancelWriting();
    CHECK(file.commit() != fail);
}

/** @brief 夹具仅接收对象形式的配置。 */
Result<void> schema(const std::string& config)
{
    return !config.empty() && config.front() == '{' ? Result<void>::success()
        : Result<void>::failure(makeError(ErrorCode::ConfigInvalid, "Expected object configuration"));
}
/** @brief 将同一业务身份映射到指定代次及其相对清单。 */
ConfiguredPlugin definition(const Runtime& runtime, const std::string& path)
{
    return {{id, {}, schema, {"business", path}}, runtime};
}

/** @brief 建立一个启用实例、一个停用实例和独立心跳的初始工作区。 */
std::string document(const Artifact& artifact, bool fail)
{
    return "formatVersion: 1\nmodules: {business: {manifest: " + artifact.locator +
           "}}\nplugins:\n- {id: item, plugin: " + id + ", module: business, config: {mode: " +
           (fail ? "fail-b" : "normal") + "}}\n- {id: off, plugin: " + id +
           ", module: business, config: {}, disabled: true}\n- {id: stay, plugin: heartbeat, config: {}}\n";
}

/** @brief 显式持有内核、配置会话及独立于待换版插件的导出任务。 */
struct Host {
    std::shared_ptr<qt::QtScheduler> scheduler = std::make_shared<qt::QtScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(scheduler);
    std::shared_ptr<ModuleManager> modules = std::make_shared<ModuleManager>();
    std::shared_ptr<KernelReconcileDriver> driver;
    std::shared_ptr<ConfigurationSession> session;
    QTimer heartbeat;
    int ticks = 0, starts = 0, stops = 0;
    std::vector<ServiceRef<int>> observations;
    continuity::DocumentWork work = continuity::DocumentWork::start(*kernel, [](const auto& task) { return wait(task); });
    bool rejectThird = false;
    int rejections = 0;

    /** @brief 由实际 Qt 模块代创建导出相同服务契约的运行定义。 */
    Runtime factory(GenerationId generation)
    {
        return take(qtRuntime(generation, {id, {}, {ServiceOutput::of<int>({"mk.version"})}}, scheduler));
    }

    /** @brief 心跳用于确认候选就绪期间仍能处理事件。 */
    Host()
    {
        QObject::connect(&heartbeat, &QTimer::timeout, [&] { ++ticks; });
    }

    /** @brief 应用配置，随后挂载同时消费文档和版本服务的独立增强实例。 */
    void open(const Runtime& runtime, const Artifact& image, const std::string& text, const QString& path)
    {
        const auto pulse = take(kernel->registerPlugin("heartbeat", [&](Context context) {
            ++starts;
            heartbeat.start(0);
            context.onCleanup([&](CleanupContext) {
                ++stops;
                heartbeat.stop();
                return completedTask();
            }).value();
            return completedTask();
        }));
        const auto definitions = take(ConfigurationDefinitions::create(
            {definition(runtime, image.locator), {{"heartbeat", {}, schema}, pulse}}));
        driver = KernelReconcileDriver::configured(scheduler, kernel, definitions);
        session = std::make_shared<ConfigurationSession>(scheduler, driver,
            std::make_shared<QtConfigurationWriter>(path), take(readConfigurationFile(path)));
        auto initial = take(session->apply(take(session->preview(text))));
        CHECK(wait(initial.settled)->value().outcome == PlanOutcome::Applied);
        const auto reader = take(kernel->registerPlugin("reader", [&](Context context) {
            continuity::readDraft(context);
            const auto ref = take(context.consume<int>({"mk.version"}));
            int version = 0;
            ref.withService([&](int& value) { version = value; }).value();
            if (rejectThird && version == 3) {
                ++rejections;
                return failedTask(makeError(ErrorCode::ActivationFailed, "reader refused C"));
            }
            observations.push_back(ref);
            return completedTask();
        }, {ServiceRequirement::of<int>({"mk.version"}),
            ServiceRequirement::of<continuity::Document>(continuity::documentKey)}));
        wait(take(kernel->mount(reader)).ready());
    }

    /** @brief 返回目标的活跃实例，并确认停用项始终未激活。 */
    InstanceId active(const std::string& name) const
    {
        InstanceId result;
        for (const auto& row : take(driver->snapshot())) {
            CHECK(row.path != "off" || row.state != InstanceState::Active);
            if (row.path == name && row.state == InstanceState::Active)
                result = row.instance;
        }
        CHECK(result.valid());
        return result;
    }

    /** @brief 检查当前 DLL 服务返回值，使用原始的文档引用继续编辑。 */
    void verify(int expected)
    {
        int actual = 0;
        CHECK(!observations.empty());
        CHECK(observations.back().withService([&](int& value) { actual = value; }).hasValue());
        CHECK(actual == expected);
        work.edit();
    }

    /** @brief 先验证配置会话关闭，再完成独立导出并关闭内核。 */
    void close(bool expectConflict = false)
    {
        const auto result = settled(session->close());
        if (expectConflict) {
            CHECK(!result->hasValue() && result->error().code == ErrorCode::CleanupFailed);
            CHECK(!result->error().causes.empty() && take(session->snapshot()).store.dirty);
            std::cout << "final save refused after external change: " << result->error().message << '\n';
        } else {
            CHECK(result->hasValue());
        }
        work.edit();
        CHECK(work.finish.resolve());
        wait(work.job);
        CHECK(wait(kernel->close())->value().quiescent);
        CHECK(starts == 1 && stops == 1 && !heartbeat.isActive());
        CHECK(scheduler->close().hasValue());
    }
};

/** @brief 运行一个隔离场景，冷启动时核对上次确认的制品、配置和实际服务。 */
void probe(const QString& mode, const QString& root, const QStringList& paths, bool cold)
{
    CHECK(paths.size() == 3);
    const auto a = install(root, paths[0], 1, cold);
    const auto b = install(root, paths[1], 2, cold);
    const auto c = install(root, paths[2], 3, cold);
    CHECK(a.package.sha256 != b.package.sha256 && a.package.sha256 != c.package.sha256 &&
          b.package.sha256 != c.package.sha256);
    Host host;
    const auto yaml = root + "/session.yaml";
    if (cold) {
        const auto selected = files::read(root + "/selected.sha256");
        const bool applied = mode == "simple" || mode == "dynamic" || mode == "disabled";
        const auto& expected = mode == "simple" ? c : applied ? b : a;
        CHECK(selected == expected.package.sha256.toLatin1());
        const auto original = files::read(yaml);
        const auto saved = take(readConfigurationFile(yaml)).text;
        const auto parsed = take(parseConfiguration(saved));
        const auto& binding = parsed.structure().modules().at("business");
        const auto& rows = parsed.structure().entries();
        CHECK(rows.at("off").disabled && !rows.at("item").disabled);
        const bool mismatch = binding != expected.locator;
        CHECK(mismatch == (mode == "index_failure"));
        if (mismatch)
            CHECK(binding == b.locator);
        if (mode == "save_conflict")
            CHECK(original == files::read(root + "/confirmed.yaml") + "\n# external\n");
        const auto runtime = take(host.kernel->registerRuntime(id, host.factory(take(expected.load()).generation)));
        // 关闭会话会刷新已接受的目标，冲突时仅在副本上重放已确认的选择。
        const auto conflict = mismatch || mode == "save_conflict";
        const auto replay = conflict ? root + "/replay.yaml" : yaml;
        if (conflict)
            CHECK(QFile::copy(root + "/confirmed.yaml", replay));
        host.open(runtime, expected, take(readConfigurationFile(replay)).text, replay);
        if (mismatch)
            CHECK(!host.session->preview(saved).hasValue());
        const int version = expected.package.version.left(1).toInt();
        host.verify(version);
        host.close();
        CHECK(files::read(yaml) == original);
        std::cout << "cold pid=" << QCoreApplication::applicationPid() << " service=" << version
                  << " indexYamlMismatch=" << mismatch << " external=" << (mode == "save_conflict") << '\n';
        return;
    }

    const auto previous = take(a.load()).generation;
    const auto old = take(host.kernel->registerRuntime(id, host.factory(previous)));
    host.open(old, a, document(a, mode == "failed_activation"), yaml);
    host.verify(1);
    CHECK(wait(take(host.session->save(1)))->value().outcome == SaveOutcome::Written);
    CHECK(QFile::copy(yaml, root + "/confirmed.yaml"));
    selectImage(root, a);
    const auto item = host.active("item");
    const auto stay = host.active("stay");
    const auto oldRef = host.observations.back();
    const auto tick = host.ticks;
    std::cout << "live pid=" << QCoreApplication::applicationPid() << " item=" << item.value()
              << " stay=" << stay.value() << " version=1 revision=1\n";

    if (mode == "baseline" || mode == "disabled") {
        const auto disabled = take(host.session->setEnabled("item", false, 1));
        CHECK(wait(disabled.settled)->value().outcome == PlanOutcome::Applied);
        CHECK(!oldRef.withService([](int&) {}).hasValue());
        host.work.edit();
        const auto normal = b.load();
        CHECK(!normal.hasValue() && normal.error().phase == "module.identity");
        std::cout << "disabled + regular load rejected " << normal.error().phase << " " << normal.error().message << '\n';
        if (mode == "baseline") {
            CHECK(wait(take(host.session->setEnabled("item", true, 2)).settled)->value().outcome == PlanOutcome::Applied);
            host.verify(1);
            host.close();
            return;
        }
    }

    const auto wrongDigest = extensions::loadQtExtension(b.package.manifestPath, id, id, a.package.sha256);
    CHECK(!wrongDigest.hasValue() && wrongDigest.error().code == ErrorCode::AbiMismatch);
    const auto stage = [&](const Artifact& artifact, GenerationId predecessor) {
        return take(stageQtModule(root.toStdString(), artifact.locator, predecessor)).generation;
    };
    const auto candidate = stage(b, previous);
    const auto next = host.factory(candidate);
    auto requestFor = [&](const Artifact& image, const Runtime& first, const Runtime& second,
                          GenerationId from, GenerationId to, std::uint64_t revision) {
        const auto definitions = take(host.driver->configurationDefinitions()->replacing(
            {definition(second, image.locator)}));
        const auto& state = take(host.session->snapshot()).coordinator;
        auto target = take(setModuleManifest(state.desired->source(), "business", image.locator));
        ReplacementRequest request;
        request.scheduler = host.scheduler;
        request.kernel = host.kernel;
        request.modules = host.modules;
        request.previous = from;
        request.candidate = to;
        request.pluginRoot = root.toStdString();
        request.definitions.push_back({first.id(), second});
        request.configurations.push_back({host.session, host.driver, definitions,
            std::make_shared<const ValidatedCandidate>(take(definitions->validate(std::move(target)))), revision});
        return request;
    };
    if (mode == "disabled") {
        const auto operation = take(ReplacementOperation::begin(requestFor(b, old, next, previous, candidate, 2)));
        const auto report = wait(operation.settled())->value();
        CHECK(report.committed && report.outcome == ReplacementOutcome::Applied);
        CHECK(host.observations.size() == 1 && !oldRef.withService([](int&) {}).hasValue());
        for (const auto& row : take(host.driver->snapshot()))
            CHECK(row.path == "stay" || row.state != InstanceState::Active);
        CHECK(wait(take(host.session->setEnabled("item", true, 3)).settled)->value().outcome == PlanOutcome::Applied);
        host.verify(2);
        CHECK(host.active("stay") == stay && host.starts == 1 && host.stops == 0);
        CHECK(wait(take(host.session->save(4)))->value().outcome == SaveOutcome::Written);
        selectImage(root, b);
        std::cout << "replaced while disabled, explicitly enabled version=2 revision=4\n";

        // C 本身可以发布服务，但增强消费者拒绝它。整个替换必须恢复 B 的新实例。
        const auto before = host.observations.back();
        const auto activeB = host.active("item");
        host.rejectThird = true;
        const auto third = stage(c, candidate);
        const auto retry = take(ReplacementOperation::begin(requestFor(c, next, host.factory(third), candidate, third, 4)));
        const auto recovery = wait(retry.settled())->value();
        CHECK(host.rejections == 1 && recovery.outcome == ReplacementOutcome::Restored);
        CHECK(!recovery.committed && recovery.recovered && !recovery.resourcesRetained);
        CHECK(!before.withService([](int&) {}).hasValue());
        CHECK(host.active("item") != activeB && host.active("stay") == stay);
        CHECK(take(host.session->snapshot()).coordinator.desiredRevision == 4);
        host.verify(2);
        host.close();
        return;
    }
    auto request = requestFor(mode == "bad_binding" ? c : b, old, next, previous, candidate, 1);
    std::vector<ServiceRef<int>> nestedRefs;
    std::vector<int> nestedVersions;
    std::shared_ptr<SubtreeReplacementOwner> owner;
    if (mode == "dynamic") {
        const Runtime source([](Context context) {
            const auto ref = take(context.consume<int>({"mk.version"}));
            int version = 0;
            ref.withService([&](int& value) { version = value; }).value();
            context.provide<int>({"mk.child"}, std::make_shared<int>(version)).value();
            return completedTask();
        }, {ServiceRequirement::of<int>({"mk.version"})}, {ServiceOutput::of<int>({"mk.child"})});
        const Runtime reader([&](Context context) {
            const auto ref = take(context.consume<int>({"mk.child"}));
            int version = 0;
            ref.withService([&](int& value) { version = value; }).value();
            // 组内能读到候选与恢复输出时，组外仍没有可用的新旧服务。
            CHECK(take(context.source()).replacement.has_value() == (version != 1));
            if (version != 1) {
                for (const auto* key : {"mk.version", "mk.child"}) {
                    const auto outside = host.kernel->services().find<int>({key});
                    CHECK(!outside.hasValue() && outside.error().code == ErrorCode::DependencyMissing);
                }
            }
            nestedRefs.push_back(ref);
            nestedVersions.push_back(version);
            if (version == 3)
                return failedTask(makeError(ErrorCode::ActivationFailed, "dynamic reader refused C"));
            return completedTask();
        }, {ServiceRequirement::of<int>({"mk.child"})});
        const auto inject = [&](const Instance& parent, const Runtime& child, const char* config) {
            const auto created = take(wait(parent.whenActiveAfter())->value().inject(child, config));
            wait(created.ready());
            return created;
        };
        auto first = inject(take(host.kernel->findInstance(item)), source, "source");
        const auto reviewed = take(host.kernel->replacementClosure({old.id()})).members;
        auto second = inject(first, reader, "reader");
        const auto missing = ReplacementOperation::begin(request);
        CHECK(!missing.hasValue() && missing.error().code == ErrorCode::ConfigConflict);
        CHECK(missing.error().message.find("restart required") != std::string::npos);
        CHECK(host.active("item") == item && second.snapshot().value().state == InstanceState::Active);
        host.verify(1);
        CHECK(nestedRefs.size() == 1);
        CHECK(nestedRefs.front().withService([](int& version) { CHECK(version == 1); }).hasValue());
        std::cout << "no owner rejected " << missing.error().message << '\n';
        owner = std::make_shared<SubtreeReplacementOwner>(host.scheduler, source);
        owner->business.emplace(reader, reader);
        request.owners.emplace(item, owner);
        // 用户确认后又增加了读者。必须在冻结前退回，重新核对四个成员。
        request.confirmedMembers = reviewed;
        const auto changed = ReplacementOperation::begin(request);
        CHECK(!changed.hasValue() && changed.error().code == ErrorCode::ConfigConflict && owner->checked == 0);
        CHECK(host.active("item") == item && nestedRefs.front().withService([](int&) {}).hasValue());
        request.confirmedMembers = take(host.kernel->replacementClosure({old.id()})).members;
        CHECK(reviewed.size() == 3 && request.confirmedMembers->size() == 4);
    }
    auto accepted = ReplacementOperation::begin(std::move(request));
    if (mode == "bad_binding") {
        CHECK(!accepted.hasValue() && accepted.error().code == ErrorCode::ConfigConflict);
        CHECK(host.active("item") == item);
        host.verify(1);
        std::cout << "binding refused " << accepted.error().message << '\n';
        host.close();
        return;
    }
    auto operation = take(std::move(accepted));
    int duringBuild = 0;
    QObject observation;
    QObject::connect(&host.heartbeat, &QTimer::timeout, &observation, [&] {
        const auto status = operation.snapshot();
        if (status.hasValue() && status.value().phase == ReplacementPhase::Building && !operation.settled().isReady())
            ++duringBuild;
    });
    if (mode == "cancel")
        CHECK(operation.cancel().hasValue());
    const auto report = wait(operation.settled())->value();
    for (const auto& error : report.errors)
        std::cout << "report " << error.phase << " " << error.message << '\n';
    const bool restored = mode == "failed_activation", cancelled = mode == "cancel";
    const auto expected = restored ? ReplacementOutcome::Restored :
                          cancelled ? ReplacementOutcome::Cancelled : ReplacementOutcome::Applied;
    CHECK(report.outcome == expected && report.recovered == restored && !report.resourcesRetained);
    CHECK(report.committed == (!restored && !cancelled));
    if (report.committed)
        CHECK(duringBuild > 0);
    if (restored)
        CHECK(std::any_of(report.errors.begin(), report.errors.end(), [](const auto& error) {
            return error.code == ErrorCode::ActivationFailed && error.message == "candidate B rejected activation";
        }));
    CHECK(host.active("stay") == stay && host.starts == 1 && host.stops == 0);
    QCoreApplication::processEvents();
    CHECK(host.ticks > tick);
    CHECK((host.active("item") == item) == cancelled);
    CHECK(oldRef.withService([](int&) {}).hasValue() == cancelled);
    CHECK(take(host.session->snapshot()).coordinator.desiredRevision == (report.committed ? 2U : 1U));
    host.verify(report.committed ? 2 : 1);
    if (owner) {
        CHECK(owner->checked == 1 && owner->rebuilt == 1 && report.instances.size() == 4);
        CHECK(nestedRefs.size() == 2 && !nestedRefs.front().withService([](int&) {}).hasValue());
        CHECK(nestedRefs.back().withService([](int& version) { CHECK(version == 2); }).hasValue());
    }
    std::cout << "committed=" << report.committed << " recovered=" << report.recovered
              << " cancelled=" << cancelled << " tickDelta=" << host.ticks - tick
              << " duringBuild=" << duringBuild << " stay=" << stay.value() << " mappings=";
    for (const auto& pair : report.instances)
        std::cout << pair.previous.value() << "->" << pair.current.value() << " ";
    std::cout << '\n';
    if (report.committed) {
        if (mode == "interruption") {
            std::cout << "stop after runtime commit, before persistence\n" << std::flush;
            std::_Exit(42);
        }
        if (mode == "save_conflict")
            files::write(yaml, files::read(yaml) + "\n# external\n");
        const auto saved = wait(take(host.session->save(2)))->value();
        if (mode == "save_conflict") {
            CHECK(saved.outcome == SaveOutcome::Conflict);
            CHECK(take(host.session->snapshot()).store.dirty);
        } else {
            CHECK(saved.outcome == SaveOutcome::Written);
            selectImage(root, b, mode == "index_failure");
        }
        host.verify(2);
        if (owner) {
            // C 的根与发布者均已就绪。最后一个动态读者拒绝 C，须重新发布整棵 B。
            const auto activeB = host.active("item");
            const auto before = host.observations.back();
            const auto savedB = files::read(yaml);
            const auto third = stage(c, candidate);
            auto attempt = requestFor(c, next, host.factory(third), candidate, third, 2);
            attempt.owners.emplace(activeB, owner);
            const auto members = take(host.kernel->replacementClosure({next.id()})).members;
            attempt.confirmedMembers = members;
            const auto retry = take(ReplacementOperation::begin(std::move(attempt)));
            const auto recovery = wait(retry.settled())->value();
            CHECK(recovery.outcome == ReplacementOutcome::Restored && recovery.recovered &&
                  !recovery.committed && !recovery.resourcesRetained);
            CHECK(std::any_of(recovery.errors.begin(), recovery.errors.end(), [](const auto& error) {
                return error.code == ErrorCode::ActivationFailed && error.message == "dynamic reader refused C";
            }));
            CHECK(owner->checked == 2 && owner->rebuilt == 3);
            CHECK(nestedVersions == std::vector<int>({1, 2, 3, 2}));
            CHECK(!before.withService([](int&) {}).hasValue());
            for (std::size_t i = 0; i < 3; ++i)
                CHECK(!nestedRefs.at(i).withService([](int&) {}).hasValue());
            CHECK(nestedRefs.at(3).withService([](int& version) { CHECK(version == 2); }).hasValue());
            CHECK(recovery.instances.size() == 4 && members.size() == 4);
            for (const auto& member : members) {
                CHECK(std::any_of(recovery.instances.begin(), recovery.instances.end(), [&](const auto& pair) {
                    return pair.previous == member.instance && pair.current.valid() && pair.current != pair.previous;
                }));
            }
            CHECK(host.active("item") != activeB && host.active("stay") == stay);
            CHECK(take(host.session->snapshot()).coordinator.desiredRevision == 2 && files::read(yaml) == savedB);
            host.verify(2);
            std::cout << "dynamic closure 3 -> 4, A -> B -> rejected C -> restored B, revision=2\n";
        }
        if (mode == "simple") {
            const auto back = stageQtModule(root.toStdString(), a.locator, candidate);
            CHECK(!back.hasValue() && back.error().code == ErrorCode::ConfigConflict);
            const auto third = stage(c, candidate);
            const auto after = host.factory(third);
            const auto refB = host.observations.back();
            const auto advance = take(ReplacementOperation::begin(requestFor(c, next, after, candidate, third, 2)));
            CHECK(wait(advance.settled())->value().committed);
            CHECK(!refB.withService([](int&) {}).hasValue());
            CHECK(!oldRef.withService([](int&) {}).hasValue());
            host.verify(3);
            CHECK(host.active("stay") == stay && host.starts == 1 && host.stops == 0);
            CHECK(wait(take(host.session->save(3)))->value().outcome == SaveOutcome::Written);
            selectImage(root, c);
            std::cout << "retired A refused, version=3 revision=3 pid=" << QCoreApplication::applicationPid() << '\n';
        }
    }
    host.close(mode == "save_conflict");
}
} // namespace

/** @brief 分别启动热运行和冷重开进程，允许指定中断场景在提交后直接退出。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try {
        const auto args = app.arguments();
        CHECK(args.size() == 4 || args.size() == 5);
        if (args.size() == 5) {
            probe(args[1], args[2], args[3].split(';'), args[4] == "cold");
        } else {
            const auto launch = [&](const QString& phase) {
                return QProcess::execute(app.applicationFilePath(), {args[1], args[2], args[3], phase});
            };
            CHECK(launch("live") == (args[1] == "interruption" ? 42 : 0));
            CHECK(launch("cold") == 0);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
