/** @file mk_capacity.cpp
 * @brief MK-A08. Distinguish instance churn, rejected images and committed Qt generations.
 */
#include "../support/module_artifacts.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QTemporaryDir>
#include <plugin_runtime/module/qt_module.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/replacement_operation.hpp>
#include <iostream>
#include <set>
#include <stdexcept>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <Psapi.h>
#include <TlHelp32.h>

using namespace plugin_runtime;
using namespace plugin_runtime::module;
namespace files = plugin_runtime::testing::modules;
namespace {
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)

template <class T> typename Task<T>::Snapshot wait(const Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady()) {
        CHECK(timer.elapsed() < 8000);
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    auto result = task.tryResult();
    if (!result->hasValue())
        throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

DWORD processThreads()
{
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    CHECK(snapshot != INVALID_HANDLE_VALUE);
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    DWORD threads = 0;
    if (Thread32First(snapshot, &entry)) {
        do {
            if (entry.th32OwnerProcessID == GetCurrentProcessId())
                ++threads;
        } while (Thread32Next(snapshot, &entry));
    }
    const auto error = GetLastError();
    CloseHandle(snapshot);
    CHECK(error == ERROR_NO_MORE_FILES && threads > 0);
    return threads;
}

void sample(const char* step, const ModuleManager& manager, int version, int failed, int live)
{
    const auto entries = manager.snapshot().value();
    int retired = 0, instances = 0, rejected = 0, current = 0;
    std::set<std::string> digests;
    for (const auto& entry : entries) {
        CHECK(entry.nativePinned && entry.nativeMapped && entry.state != ModuleState::Unloaded && !entry.replacement);
        CHECK(digests.insert(entry.manifest.sha256).second);
        if (entry.role == GenerationRole::Retired)
            ++retired;
        else if (entry.role == GenerationRole::Candidate) {
            CHECK(entry.failure && entry.state == ModuleState::Failed);
            ++rejected;
        } else {
            CHECK(entry.manifest.moduleVersion == std::to_string(version) + ".0.0");
            ++current;
        }
        for (const auto& record : entry.resources.records) {
            CHECK(record.kind != ResourceKind::Call && record.kind != ResourceKind::SetupTask &&
                  record.kind != ResourceKind::CleanupTask);
            if (record.kind == ResourceKind::Instance) {
                CHECK(entry.role == GenerationRole::Current);
                ++instances;
            }
        }
    }
    CHECK(instances == live && rejected == failed && retired == version - 1 && current == 1);
    DWORD handles = 0;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    CHECK(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), memory.cb));
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &handles));
    std::cout << "MK-A08 " << step << " pid=" << GetCurrentProcessId() << " version=" << version
              << " generations=" << entries.size() << " retired=" << retired << " failed=" << rejected
              << " instances=" << instances << " privateBytes=" << memory.PrivateUsage << " handles=" << handles
              << " threads=" << processThreads() << '\n';
}

void run(const QString& root, const QStringList& images)
{
    // Image zero is an invalid Qt root. Indices 1..N each name a distinct valid build.
    CHECK(images.size() == 3 || images.size() == 65);
    const auto install = [&](int index) {
        return files::install(images[index], root + "/" + QString::number(index), "org.pluginruntime.qt.example",
                              QJsonArray{"org.pluginruntime.qt.page", "org.pluginruntime.qt.settings"}, "qt-ui",
                              QString::number(index == 0 ? 2 : index) + ".0.0").toStdString();
    };
    const auto directory = root.toStdString();
    auto scheduler = std::make_shared<qt::QtScheduler>();
    auto kernel = std::make_shared<Kernel>(scheduler);
    auto modules = std::make_shared<ModuleManager>();
    CHECK(modules->snapshot().value().empty());
    const auto first = install(1);
    auto generation = loadQtModule(directory, first).value().generation;
    const auto runtime = [&](GenerationId id) {
        return qtRuntime(id, {"org.pluginruntime.qt.page", {}, {}}, scheduler).value();
    };
    auto active = kernel->registerRuntime("counter", runtime(generation)).value();
    for (int i = 1; i <= 1000; ++i) {
        const auto instance = kernel->mount(active).value();
        wait(instance.ready());
        CHECK(wait(instance.stop())->value().quiescent);
        CHECK(instance.snapshot().value().state == InstanceState::Disposed);
        if (i == 1 || i == 1000) {
            const auto same = loadQtModule(directory, first).value();
            CHECK(same.reused && same.generation == generation && kernel->snapshot().value().instances.empty());
            sample(i == 1 ? "cycle-1" : "cycle-1000", *modules, 1, 0, 0);
        }
    }
    auto instance = kernel->mount(active).value();
    wait(instance.ready());
    const auto invalid = install(0);
    const auto rejected = stageQtModule(directory, invalid, generation);
    CHECK(!rejected.hasValue() && rejected.error().code == ErrorCode::AbiProtocol);
    std::cout << "MK-A08 rejected " << rejected.error().phase << " " << rejected.error().message << '\n';
    CHECK(!stageQtModule(directory, invalid, generation).hasValue());
    CHECK(instance.snapshot().value().state == InstanceState::Active);
    sample("failed-candidate", *modules, 1, 1, 1);

    for (int version = 2; version < images.size(); ++version) {
        const auto path = install(version);
        const auto staged = stageQtModule(directory, path, generation);
        if (version == 64) {
            // 63 distinct good builds and the failed candidate already occupy all slots.
            CHECK(!staged.hasValue() && staged.error().code == ErrorCode::ModulePinned &&
                  staged.error().phase == "module.catalog");
            std::cout << "MK-A08 overflow " << staged.error().phase << " " << staged.error().message << '\n';
            CHECK(instance.snapshot().value().state == InstanceState::Active);
            const auto extra = kernel->mount(active).value();
            wait(extra.ready());
            CHECK(wait(extra.stop())->value().quiescent);
            sample("limit", *modules, version - 1, 1, 1);
            break;
        }
        if (!staged.hasValue())
            throw std::runtime_error(staged.error().phase + " " + staged.error().message);
        CHECK(!staged.value().reused);
        auto next = runtime(staged.value().generation);
        ReplacementRequest request;
        request.scheduler = scheduler;
        request.kernel = kernel;
        request.modules = modules;
        request.previous = generation;
        request.candidate = staged.value().generation;
        request.definitions.push_back({active.id(), next});
        const auto previous = instance.snapshot().value().instance;
        auto operation = ReplacementOperation::begin(std::move(request));
        if (!operation.hasValue())
            throw std::runtime_error(operation.error().phase + " " + operation.error().message);
        const auto report = wait(operation.value().settled())->value();
        CHECK(report.outcome == ReplacementOutcome::Applied && report.committed && !report.resourcesRetained);
        CHECK(report.instances.size() == 1 && report.instances.front().previous == previous);
        instance = kernel->findInstance(report.instances.front().current).value();
        wait(instance.ready());
        CHECK(instance.snapshot().value().runtime == next.id());
        active = std::move(next);
        generation = staged.value().generation;
        if (version == 2 || version % 16 == 0 || version == 63)
            sample("committed", *modules, version, 1, 1);
    }
    const auto reverse = stageQtModule(directory, first, generation);
    CHECK(!reverse.hasValue() && reverse.error().code == ErrorCode::ConfigConflict &&
          reverse.error().phase == "module.stage");
    std::cout << "MK-A08 retired " << reverse.error().phase << " " << reverse.error().message << '\n';
    CHECK(wait(kernel->close())->value().quiescent);
    CHECK(scheduler->close().hasValue());
    sample("closed", *modules, images.size() == 3 ? 2 : 63, 1, 0);
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try {
        const auto args = app.arguments();
        CHECK(args.size() == 4);
        QTemporaryDir temporary(args[2] + "/run-XXXXXX");
        CHECK(temporary.isValid());
        temporary.setAutoRemove(false); // The CMake parent removes mapped images after process exit.
        const auto images = args[3].split(';');
        CHECK((args[1] == "capacity" && images.size() == 65) ||
              (args[1] == "capacity_smoke" && images.size() == 3));
        run(temporary.path(), images);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
