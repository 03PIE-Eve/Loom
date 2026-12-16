/** @file live_update.cpp
 * @brief 在三件预装插件全部运行时，从桌面公开的审阅和安装入口验证普通业务包的换代与恢复。
 */
#include "live_update.hpp"
#include "workbench.hpp"
#include <plugin_runtime/module/manager.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QTest>
#include <QVariant>
#include <algorithm>
#include <stdexcept>

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)
#include "../continuity/document_work.hpp"

namespace plugin_runtime::workbench {
namespace {
constexpr auto identity = "org.loom.test.live";

/** @brief 只从父进程复制到临时安装目录的归档取包。 */
QString archive(int version)
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("live-%1.pluginpkg").arg(version));
}

/** @brief 等待真实异步结算，包括预期中的拒绝。 */
template <class T> auto settled(const Task<T>& task)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!task.isReady()) {
        CHECK(elapsed.elapsed() < 10000);
        QTest::qWait(5);
    }
    return task.tryResult();
}

/** @brief 保留宿主返回的失败阶段和原因。 */
template <class T> auto wait(const Task<T>& task)
{
    const auto result = settled(task);
    if (!result->hasValue())
        throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

/** @brief 交叉检查安装索引、运行登记、已映射 DLL 摘要、活跃实例和实际工厂进入顺序。 */
Context running(Workbench& host, int version, const QString& trace)
{
    const auto expected = extensions::Catalog::preview(archive(version)).value();
    CHECK(expected.moduleId == identity && expected.version == QString::number(version) + ".0.0");
    CHECK(expected.lifecycle == "replaceWhenIdle");
    const auto controls = host.extensionControls();
    const auto inventory = controls->list().value();
    const auto item = std::find_if(inventory.begin(), inventory.end(), [](const auto& entry) {
        return entry.id == identity;
    });
    CHECK(item != inventory.end() && item->packageHash == expected.packageHash && item->version == expected.version);
    CHECK(item->instances == 1 && !item->pending && !item->missing && item->enablement == ui::ExtensionEnablement::Enabled);
    const auto sources = controls->outputSources().value();
    const auto source = std::find_if(sources.begin(), sources.end(), [](const auto& entry) {
        return entry.moduleId == identity;
    });
    CHECK(source != sources.end() && source->pluginId == identity && source->moduleVersion == expected.version.toStdString());
    const auto images = module::ModuleManager{}.snapshot().value();
    CHECK(std::any_of(images.begin(), images.end(), [&](const auto& image) {
        return image.generation == source->generation && image.role == module::GenerationRole::Current &&
               image.manifest.moduleId == identity && image.manifest.moduleVersion == source->moduleVersion &&
               image.manifest.sha256 == expected.sha256.toStdString();
    }));
    const auto state = host.kernel->snapshot().value();
    const auto row = std::find_if(state.instances.begin(), state.instances.end(), [&](const auto& instance) {
        return instance.runtime == source->runtime && instance.state == InstanceState::Active;
    });
    CHECK(row != state.instances.end());
    CHECK(QCoreApplication::instance()->property("loom.test.live.activations").toString() == trace);
    return wait(host.kernel->findInstance(row->instance).value().whenActiveAfter())->value();
}
} // namespace

/** @brief 更新失败要恢复旧定义的新实例；重新启动时只应装载最后确认的 B。 */
void exerciseLiveUpdate(Workbench& host, bool reopened)
{
    const auto controls = host.extensionControls();
    CHECK(controls && controls->preview && controls->installReviewed && controls->outputSources);
    if (reopened) {
        running(host, 2, "2");
        return;
    }
    const auto kernel = host.kernel;
    const auto session = host.session;
    auto work = testing::continuity::DocumentWork::start(*kernel, [](const auto& task) { return wait(task); });
    try {
        const auto first = wait(controls->preview(archive(1)))->value();
        CHECK(first.item.id == identity && first.installedHash.isEmpty() && first.impactFingerprint.isEmpty());
        wait(controls->installReviewed(first));
        const auto a = running(host, 1, "1");
        work.edit();

        const auto second = wait(controls->preview(archive(2)))->value();
        CHECK(second.installedHash == first.sha256 && second.impactFingerprint.size() == 64);
        CHECK(second.affectedInstances.size() == 1 && second.affectedInstances.first().contains(identity));
        auto stale = second;
        stale.installedHash = QString(64, QLatin1Char('f'));
        CHECK(!settled(controls->installReviewed(stale))->hasValue());
        stale = second;
        stale.impactFingerprint.clear();
        CHECK(!settled(controls->installReviewed(stale))->hasValue());
        stale = second;
        stale.affectedInstances.clear();
        CHECK(!settled(controls->installReviewed(stale))->hasValue());
        const auto pending = controls->installReviewed(second);
        CHECK(host.updateStatus().contains(identity) && host.cancelPendingUpdate());
        const auto cancelled = settled(pending);
        CHECK(!cancelled->hasValue() && cancelled->error().code == ErrorCode::OperationCancelled);
        CHECK(host.updateStatus().isEmpty());
        CHECK(a.identity().hasValue());
        running(host, 1, "1");
        const auto applying = controls->installReviewed(second);
        CHECK(host.updateStatus().contains(identity));
        wait(applying);
        CHECK(host.updateStatus().isEmpty() && !host.cancelPendingUpdate());
        const auto b = running(host, 2, "12");
        CHECK(!a.identity().hasValue());
        const auto before = b.identity().value();
        const auto revision = session->snapshot().value().coordinator.desiredRevision;
        work.edit();

        // 本地选择原来的 A 只能在重启后生效，预览期间不能出现对 B 的在线拆除计划。
        const auto older = wait(controls->preview(archive(1)))->value();
        CHECK(older.installedHash == second.sha256 && older.sha256 == first.sha256);
        CHECK(older.impactFingerprint.isEmpty() && older.affectedInstances.isEmpty() && !older.waitingForIdle);
        CHECK(running(host, 2, "12").identity().value().instance == before.instance);

        const auto third = wait(controls->preview(archive(3)))->value();
        CHECK(third.installedHash == second.sha256 && third.impactFingerprint.size() == 64);
        const auto rejected = settled(controls->installReviewed(third));
        CHECK(!rejected->hasValue() && rejected->error().code == ErrorCode::ActivationFailed);
        const auto restored = running(host, 2, "1232");
        CHECK(!b.identity().hasValue() && restored.identity().value().instance != before.instance);
        CHECK(host.kernel == kernel && host.session == session && kernel->replacements().value().empty());
        CHECK(session->snapshot().value().coordinator.desiredRevision == revision);
        work.edit();
    } catch (...) {
        // 失败时也放行普通导出，避免测试清理等待自己的未决任务。
        work.finish.resolve();
        throw;
    }
    CHECK(work.finish.resolve());
    wait(work.job);
}
} // namespace plugin_runtime::workbench
