/** @file installed_native.cpp
 * @brief 宿主装载从安装树独立构建的 C DLL，分别验证摘要、协商与生命周期边界。
 */
#include "../support/module_artifacts.hpp"
#include <plugin_runtime/module/manager.hpp>
#include <plugin_runtime/module/native.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <QCoreApplication>
#include <QLibrary>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::module;

/** @brief 保留 Release 断言并报告失败的具体阶段。 */
void require(bool ok, const char* stage)
{
    if (!ok)
        throw std::runtime_error(stage);
}

/** @brief 仅从宿主已映射的驻留夹具读取调用次数，不通过测试入口创建实例。 */
unsigned count(const QString& path, const char* name)
{
    const auto address = QLibrary::resolve(path, name);
    require(address != nullptr, name);
    unsigned (*counter)() = nullptr;
    static_assert(sizeof(counter) == sizeof(address));
    std::memcpy(&counter, &address, sizeof(counter));
    return counter();
}

/** @brief 逐步驱动真实业务会话。清理成功必须包含实例销毁和代次排空。 */
void check(const QString& kind, const QString& root, const QString& image)
{
    namespace files = plugin_runtime::testing::modules;
    const auto manifest = files::install(image, root + "/module", "org.pluginruntime.business",
                                         QJsonArray{"org.pluginruntime.plugin"});
    if (kind == "digest") {
        auto json = QJsonDocument::fromJson(files::read(manifest)).object();
        json["sha256"] = QString(64, QLatin1Char('0'));
        files::write(manifest, QJsonDocument(json).toJson());
    }
    ModuleManager manager;
    const auto loaded = manager.load(root.toStdString(), manifest.toStdString());
    if (kind == "digest") {
        require(!loaded.hasValue() && loaded.error().phase == "module.hash" && manager.snapshot().value().empty(),
                "bad digest reached module mapping");
        std::cout << "digest: module.hash, no generation\n";
        return;
    }
    require(loaded.hasValue(), "module discovery");
    const auto id = loaded.value().generation;
    const auto mapped = manager.snapshot().value().at(0);
    require(mapped.nativeMapped && mapped.descriptorAccepted, "descriptor");
    const auto path = QString::fromStdString(mapped.libraryPath);
    auto scheduler = std::make_shared<testing::FakeScheduler>();
    const auto session = NativeModule::open(manager, id, scheduler);
    require(count(path, "plugin_runtime_business_fixture_queries") == 1, "business query count");
    if (kind == "major" || kind == "short_table" || kind == "required") {
        require(!session.hasValue() && session.error().code == ErrorCode::AbiMismatch &&
                    session.error().phase == "module.abi.table",
                "business negotiation not rejected at the table");
        require(!manager.snapshot().value().at(0).businessAccepted &&
                    count(path, "plugin_runtime_business_fixture_creates") == 0,
                "invalid ABI reached create");
        std::cout << kind.toStdString() << ": module.abi.table, queries=1 creates=0\n";
        return;
    }
    require((kind == "base" || kind == "prefix") && session.hasValue(), "compatible ABI");
    const auto instance = session.value().create("org.pluginruntime.plugin", "\"sync\"", InstanceId{1}, 1).value();
    const auto started = instance.start();
    scheduler->runUntilIdle().value();
    require(started.isReady() && started.tryResult()->hasValue() &&
                instance.snapshot().value().state == NativeInstanceState::Started &&
                count(path, "plugin_runtime_business_fixture_creates") == 1,
            "business start");
    const auto stopped = session.value().close();
    scheduler->runUntilIdle().value();
    const auto report = stopped.tryResult();
    require(report && report->hasValue() && report->value().quiescent && report->value().errors.empty() &&
                instance.snapshot().value().state == NativeInstanceState::Destroyed,
            "business stop");
    manager.drain(id).value();
    const auto finalState = manager.snapshot().value().at(0);
    require(finalState.state == ModuleState::Resident && finalState.resources.records.empty(), "module drain");
    std::cout << kind.toStdString() << ": queries=1 creates=1 Started -> Destroyed -> Resident, no resources\n";
}
} // namespace

/** @brief 一个进程验证一种 DLL，隔离 C 静态计数器与驻留映像。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    try {
        require(args.size() == 4, "expected case, root, image");
        check(args.at(1), args.at(2), args.at(3));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << args.value(1).toStdString() << ": " << error.what() << '\n';
        return 1;
    }
}
