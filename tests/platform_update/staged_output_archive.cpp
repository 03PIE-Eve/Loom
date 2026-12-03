/** @file staged_output_archive.cpp
 * @brief Drive output history across processes using the shipped desktop and logs modules.
 */
#include "staged_output_archive.hpp"
#include "workbench.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
#include <map>
#include <stdexcept>
#include <vector>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;
using ui::OutputLevel;
using ui::detail::DesktopArchiveHandle;

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class T>
T checked(Result<T> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().phase + " " + result.error().message);
    return std::move(result).value();
}

void checked(Result<void> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().phase + " " + result.error().message);
}

template<class Predicate>
void until(Predicate condition, const char* message)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        require(timer.elapsed() < 8000, message);
        QTest::qWait(5);
    }
}

void await(const Task<void>& task)
{
    until([&] { return task.isReady(); }, "A staged output fixture did not become ready.");
    checked(*task.tryResult());
}

void barrier(Workbench& host)
{
    Promise<void> reached;
    require(host.scheduler->post({[reached] { reached.resolve(); },
        [reached] { reached.reject(makeError(ErrorCode::SchedulerClosed, "Output fixture barrier discarded.")); }}),
        "Could not post the output fixture barrier.");
    await(reached.task());
}

DesktopArchiveHandle getArchive(Workbench& host)
{
    const auto bindings = checked(host.kernel->services().snapshot());
    const auto binding = std::find_if(bindings.cbegin(), bindings.cend(), [](const auto& candidate) {
        return candidate.key.name == desktopLogServiceKey && candidate.state == BindingState::Published;
    });
    require(binding != bindings.cend(), "The fitted runtime did not publish its archive.");
    const auto service = checked(host.kernel->services().find<DesktopArchiveHandle>(binding->key));
    DesktopArchiveHandle archive;
    checked(service.withService([&](const auto& current) { archive = current; }));
    require(bool(archive), "The fitted runtime published an empty archive.");
    return archive;
}

template<class T>
T* find(const char* name)
{
    T* object = nullptr;
    until([&] {
        for (auto* window : QApplication::topLevelWidgets())
            if ((object = window->findChild<T*>(QLatin1String(name)))) return true;
        return false;
    }, name);
    return object;
}

QAction* menuAction(const QString& name)
{
    auto* menu = find<QToolButton>("PluginRuntimeOutputMore")->menu();
    require(menu && QMetaObject::invokeMethod(menu, "aboutToShow", Qt::DirectConnection),
            "Could not populate the output menu.");
    for (auto* action : menu->actions())
        if (action->text() == name) return action;
    throw std::runtime_error("Missing output action " + name.toStdString());
}

void exportTo(const QString& path)
{
    QTimer picker;
    QObject::connect(&picker, &QTimer::timeout, &picker, [&] {
        for (auto* window : QApplication::topLevelWidgets()) {
            auto* dialog = qobject_cast<QFileDialog*>(window);
            if (!dialog || !dialog->isVisible()) continue;
            dialog->selectFile(path);
            QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection);
            picker.stop();
            return;
        }
    });
    picker.start(10);
    menuAction(QString::fromUtf8("Export Filtered Records…"))->trigger();
    require(!picker.isActive(), "The output export picker did not open.");
}

void select(QComboBox* control, const QVariant& key, const char* context)
{
    const auto index = control->findData(key);
    require(index >= 0, context);
    control->setCurrentIndex(index);
}

QByteArray bytes(const QString& path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Could not read a staged output artifact.");
    const auto output = file.readAll();
    require(file.error() == QFileDevice::NoError, "Could not finish reading a staged output artifact.");
    return output;
}

QDir runDirectory(const DesktopArchiveHandle& archive, const QString& run)
{
    const auto root = archive->directoryFor(run);
    require(!root.isEmpty(), "The requested run has no archive root.");
    return QDir(QDir(root).filePath(run));
}

QStringList segments(const QDir& directory)
{
    return directory.entryList({"events-*.jsonl"}, QDir::Files, QDir::Name);
}

QByteArray eventBytes(const QDir& directory)
{
    QByteArray result;
    for (const auto& file : segments(directory)) result += bytes(directory.filePath(file));
    return result;
}

std::map<QString, QByteArray> digests(const QDir& directory)
{
    std::map<QString, QByteArray> result;
    for (const auto& file : segments(directory))
        result.emplace(file, QCryptographicHash::hash(bytes(directory.filePath(file)), QCryptographicHash::Sha256));
    return result;
}

QString number(std::uint64_t value) { return QString::number(static_cast<qulonglong>(value)); }

void receipt(const QString& workspace, const QJsonObject& proof)
{
    QSaveFile file(QDir(workspace).filePath("archive-fixture.json"));
    const auto data = QJsonDocument(proof).toJson(QJsonDocument::Compact);
    require(file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit(),
            "Could not save the staged output fixture receipt.");
}

QJsonObject receipt(const QString& workspace)
{
    const auto proof = QJsonDocument::fromJson(bytes(QDir(workspace).filePath("archive-fixture.json"))).object();
    require(!proof.value("run").toString().isEmpty(), "The seed process did not identify its archived run.");
    return proof;
}

Context mount(Workbench& host, const Runtime& runtime,
              const std::shared_ptr<std::vector<Context>>& contexts, const PublicationGroup* group = nullptr)
{
    const auto before = contexts->size();
    const auto instance = group ? checked(host.kernel->mountHeld(*group, runtime)) : checked(host.kernel->mount(runtime));
    await(instance.ready());
    require(contexts->size() == before + 1, "The input fixture did not receive an active context.");
    return contexts->back();
}

Runtime fixture(Workbench& host, const char* name, const std::shared_ptr<std::vector<Context>>& contexts)
{
    return checked(host.kernel->registerPlugin(name, [contexts](Context context) {
        contexts->push_back(std::move(context));
        return completedTask();
    }));
}

void seedHistory(Workbench& host, const QString& workspace, const DesktopArchiveHandle& archive)
{
    const auto contexts = std::make_shared<std::vector<Context>>();
    const auto runtime = fixture(host, "archive.example", contexts);
    const auto first = mount(host, runtime, contexts);
    const auto second = mount(host, runtime, contexts);
    const auto output = host.desktop()->output();
    require(bool(output), "The desktop did not publish output.");
    checked(output->write(first, "same", "early instance only"));
    for (int i = 0; i < 210; ++i) checked(output->write(second, "same", "recent instance " + std::to_string(i)));
    for (int i = 1; i <= 1311; ++i) checked(host.writeOutput("sample-row-" + std::to_string(i), OutputLevel::Warning));
    checked(host.writeOutput("other-row fixture-only-token", OutputLevel::Error));
    const auto firstOwner = checked(first.identity());
    receipt(workspace, {{"run", archive->currentRun()}, {"first", number(firstOwner.instance.value())},
        {"firstEpoch", number(firstOwner.epoch)}, {"second", number(checked(second.identity()).instance.value())}});
}

void readHistory(const QString& workspace, const DesktopArchiveHandle& archive)
{
    const auto proof = receipt(workspace);
    const auto run = proof.value("run").toString();
    const auto directory = runDirectory(archive, run);
    const auto before = digests(directory);
    require(!before.empty() && !directory.exists("active.lock"), "The history fixture was not finalized.");
    find<QAction>("PluginRuntimePreviousOutput")->trigger();
    auto* runs = find<QComboBox>("PluginRuntimeOutputRun");
    require(runs->count() == 2 && runs->currentData().toString() == run, "The previous-run action did not select the seeded archive.");
    auto* editor = find<QPlainTextEdit>("WorkbenchHostOutput");
    auto* search = find<QLineEdit>("PluginRuntimeOutputSearch");
    auto* levels = find<QComboBox>("PluginRuntimeOutputLevel");
    auto* sources = find<QComboBox>("PluginRuntimeOutputTarget");
    auto* instances = find<QComboBox>("PluginRuntimeOutputInstance");
    select(sources, QStringLiteral("plugin/archive.example"), "Historical instance source is missing.");
    require(!editor->toPlainText().contains("early instance only"), "The recent projection ignored its page limit.");
    const auto first = proof.value("first").toString();
    const auto second = proof.value("second").toString();
    require(instances->findData(first) >= 0 && instances->findData(second) >= 0, "Historical instance selectors are missing.");
    select(instances, first + '/' + proof.value("firstEpoch").toString(), "Historical epoch selector is missing.");
    require(editor->toPlainText().contains("early instance only") && !editor->toPlainText().contains("recent instance"),
            "Instance and epoch filtering used the wrong owner.");
    search->setText("deliberately empty");
    require(editor->toPlainText().isEmpty() && instances->findData(second) >= 0, "Empty search changed the historical instance inventory.");
    search->clear();
    select(instances, second, "The second archived instance is missing.");
    require(editor->toPlainText().contains("recent instance 209") && !editor->toPlainText().contains("early instance only"),
            "The alternate instance did not restore its archived tail.");
    sources->setCurrentIndex(0);
    search->setText("sample-row-");
    select(levels, static_cast<int>(OutputLevel::Warning), "Historical warning severity is missing.");
    require(levels->count() == 5 && editor->toPlainText().count("sample-row-") == 200, "The warning history window has the wrong size.");
    menuAction("Load Previous Page")->trigger();
    require(editor->toPlainText().count("sample-row-") == 400, "First historical page did not extend the window.");
    menuAction("Load Previous Page")->trigger();
    require(editor->toPlainText().count("sample-row-") == 600, "Second historical page did not extend the window.");
    for (int page = 0; page < 4; ++page) menuAction("Load Previous Page")->trigger();
    require(editor->toPlainText().count("sample-row-") == 1000 &&
            editor->toPlainText().contains("sample-row-1\n") && !editor->toPlainText().contains("sample-row-1311"),
            "Paging did not preserve the capped older window.");
    menuAction("Go to Latest Page")->trigger();
    require(editor->toPlainText().count("sample-row-") == 200 && editor->toPlainText().contains("sample-row-1311") &&
            !editor->toPlainText().contains("other-row"), "Latest paging bypassed the active filter.");
    select(levels, static_cast<int>(OutputLevel::Error), "Historical error severity is missing.");
    require(editor->toPlainText().isEmpty(), "Severity filtering retained lower level records.");
    select(levels, static_cast<int>(OutputLevel::Warning), "Historical warning severity is missing.");
    const auto exported = QDir(workspace).filePath("filtered.txt");
    exportTo(exported);
    auto rows = bytes(exported).split('\n');
    require(!rows.isEmpty() && rows.takeLast().isEmpty() && rows.size() == 1311,
            "Filtered export did not include every archived result.");
    for (int i = 0; i < rows.size(); ++i)
        require(rows.at(i).endsWith("sample-row-" + QByteArray::number(i + 1)), "Filtered export lost record ordering.");
    const auto forbidden = directory.filePath("unwanted-export.txt");
    exportTo(forbidden);
    require(!QFile::exists(forbidden), "Export wrote into the archive directory.");
    find<QAction>("PluginRuntimeClearOutput")->trigger();
    require(editor->toPlainText().isEmpty(), "Clear did not reset the view.");
    find<QAction>("PluginRuntimePreviousOutput")->trigger();
    require(editor->toPlainText().contains("sample-row-1311") && digests(directory) == before,
            "History navigation or export modified the immutable archive.");
}

void seedPublication(Workbench& host, const QString& workspace, const DesktopArchiveHandle& archive)
{
    const auto contexts = std::make_shared<std::vector<Context>>();
    const auto output = host.desktop()->output();
    require(bool(output), "The desktop did not publish output.");
    const auto notice = checked(host.kernel->services().find<ui::NotificationService>({notificationsService}));
    const auto post = [&](const Context& owner, ui::Notification notification) {
        std::uint64_t sequence = 0;
        checked(notice.withService([&](auto& endpoint) { sequence = checked(endpoint.post(owner, std::move(notification))); }));
        return sequence;
    };
    find<QAction>("PluginRuntimeOpenOutput")->trigger();
    auto* targets = find<QComboBox>("PluginRuntimeOutputTarget");
    auto* editor = find<QPlainTextEdit>("WorkbenchHostOutput");
    const auto ordinary = mount(host, fixture(host, "staged.values.ordinary", contexts), contexts);
    const auto run = archive->currentRun();
    const auto directory = runDirectory(archive, run);
    const auto immediate = checked(output->write(ordinary, "通知", "l2-immediate"));
    until([&] { return eventBytes(directory).contains("l2-immediate"); }, "Ordinary output did not reach the archive.");

    auto firstGroup = checked(host.kernel->holdPublication());
    auto secondGroup = checked(host.kernel->holdPublication());
    auto abandoned = checked(host.kernel->holdPublication());
    const auto first = mount(host, fixture(host, "staged.values.first", contexts), contexts, &firstGroup);
    const auto second = mount(host, fixture(host, "staged.values.second", contexts), contexts, &secondGroup);
    const auto rejected = mount(host, fixture(host, "staged.values.abandoned", contexts), contexts, &abandoned);
    const auto firstSequence = checked(output->write(first, "first", "l2-first"));
    const auto secondSequence = checked(output->write(second, "second", "l2-second"));
    require(firstSequence < secondSequence, "Held output sequence did not increase.");
    require(post(first, {ui::NotificationLevel::Info, "l2-first-notice", {}}) == 1 &&
            post(second, {ui::NotificationLevel::Warning, "l2-second-notice", OperationId{42}}) == 2,
            "Held notification sequence did not increase.");
    const auto abandonedSequence = checked(output->write(rejected, "abandoned-only", "l2-abandoned"));
    require(post(rejected, {ui::NotificationLevel::Info, "l2-abandoned-notice", {}}) == 3,
            "The aborted notice fixture did not reserve its sequence.");
    barrier(host);
    const auto held = eventBytes(directory);
    const auto live = editor->toPlainText();
    require(!held.contains("l2-first") && !held.contains("l2-second") && !held.contains("l2-abandoned") &&
            !live.contains("l2-first") && !live.contains("l2-second") && !live.contains("l2-abandoned") &&
            targets->findData("plugin/staged.values.ordinary") >= 0 &&
            targets->findData("plugin/staged.values.first") < 0 && targets->findData("plugin/staged.values.second") < 0 &&
            targets->findData("plugin/staged.values.abandoned") < 0, "Held data appeared in the output view or on disk.");
    checked(notice.withService([&](auto& endpoint) {
        require(checked(endpoint.snapshot()).empty(), "Held notifications appeared in the live list.");
    }));

    checked(secondGroup.commit());
    barrier(host);
    until([&] { return eventBytes(directory).contains("l2-second-notice"); }, "Committed second group did not reach disk.");
    const auto partial = eventBytes(directory);
    require(partial.contains("l2-second") && !partial.contains("l2-first") && !partial.contains("l2-abandoned") &&
            targets->findData("plugin/staged.values.second") >= 0 && targets->findData("plugin/staged.values.first") < 0,
            "Publishing one group leaked another group's output.");
    checked(abandoned.abort());
    checked(firstGroup.commit());
    barrier(host);
    require(targets->findData("plugin/staged.values.first") >= 0 && targets->findData("plugin/staged.values.abandoned") < 0,
            "Committed and aborted groups were not distinguished in the view.");
    const auto afterAbort = checked(output->write(ordinary, "log", "l2-after-abort"));
    require(afterAbort > abandonedSequence, "Aborting a group reused an already reserved output sequence.");

    const auto published = checked(output->snapshot());
    const auto mirroredSequence = [&](const char* marker) {
        const auto item = std::find_if(published.cbegin(), published.cend(), [&](const auto& row) { return row.text == marker; });
        require(item != published.cend(), "Committed notification was not mirrored as output.");
        return item->sequence;
    };
    const auto expected = [](const Context& context, const QString& text, const QString& source,
                             const QString& channel, std::uint64_t sequence, OutputLevel level, QString operation = {}) {
        const auto owner = checked(context.identity());
        const auto instance = number(owner.instance.value()), epoch = number(owner.epoch);
        QJsonObject row{{"text", text}, {"source", source}, {"instance", instance}, {"epoch", epoch},
                        {"channel", QStringLiteral("plugin/%1/%2/%3").arg(instance, epoch, channel)},
                        {"sequence", number(sequence)}, {"level", static_cast<int>(level)}};
        if (!operation.isEmpty()) row.insert("notificationOperation", operation);
        return row;
    };
    receipt(workspace, {{"run", run}, {"rows", QJsonArray{
        expected(ordinary, "l2-immediate", "plugin/staged.values.ordinary", "通知", immediate, OutputLevel::Info),
        expected(second, "l2-second", "plugin/staged.values.second", "second", secondSequence, OutputLevel::Info),
        expected(second, "l2-second-notice", "plugin/staged.values.second", "通知", mirroredSequence("l2-second-notice"), OutputLevel::Warning, "42"),
        expected(first, "l2-first", "plugin/staged.values.first", "first", firstSequence, OutputLevel::Info),
        expected(first, "l2-first-notice", "plugin/staged.values.first", "通知", mirroredSequence("l2-first-notice"), OutputLevel::Info, "0"),
        expected(ordinary, "l2-after-abort", "plugin/staged.values.ordinary", "log", afterAbort, OutputLevel::Info)}}});
}

void readPublication(const QString& workspace, const DesktopArchiveHandle& archive)
{
    const auto proof = receipt(workspace);
    const auto run = proof.value("run").toString();
    const auto directory = runDirectory(archive, run);
    const auto metadata = QJsonDocument::fromJson(bytes(directory.filePath("run.json"))).object();
    require(metadata.value("run").toString() == run && metadata.value("ended").isString() &&
            metadata.value("hasNotifications").toBool() && !directory.exists("active.lock"), "The publication archive did not finalize cleanly.");
    const auto before = eventBytes(directory);
    require(!before.isEmpty() && before.endsWith('\n') && !before.contains("abandoned-only") && !before.contains("l2-abandoned"),
            "The closed archive contained discarded data or an incomplete record.");
    const auto expected = proof.value("rows").toArray();
    int index = 0;
    quint64 previousEvent = 0;
    for (const auto& line : before.chopped(1).split('\n')) {
        const auto row = QJsonDocument::fromJson(line).object();
        require(!row.isEmpty(), "The closed archive contains an invalid JSON record.");
        if (!row.value("text").toString().startsWith("l2-")) continue;
        require(index < expected.size(), "The closed archive published extra fixture records.");
        const auto wanted = expected.at(index++).toObject();
        for (const auto* key : {"text", "source", "instance", "epoch", "channel", "sequence", "level", "notificationOperation"})
            require(row.value(QLatin1String(key)) == wanted.value(QLatin1String(key)), "An archived record lost its original publication identity.");
        const auto event = row.value("event").toString().toULongLong();
        require(event > previousEvent, "Archived event order did not follow commit order.");
        previousEvent = event;
    }
    require(index == expected.size(), "The closed archive lost a committed fixture record.");
    find<QAction>("PluginRuntimePreviousOutput")->trigger();
    select(find<QComboBox>("PluginRuntimeOutputRun"), run, "The previous publication run is unavailable.");
    auto* sources = find<QComboBox>("PluginRuntimeOutputTarget");
    require(sources->findData("plugin/staged.values.abandoned") < 0, "The aborted source was restored from disk.");
    select(sources, QStringLiteral("plugin/staged.values.first"), "The committed source was not restored from disk.");
    const auto recovered = find<QPlainTextEdit>("WorkbenchHostOutput")->toPlainText();
    require(recovered.split('\n').size() == 2 && recovered.contains("l2-first-notice") &&
            recovered.contains("l2-first\n") && !recovered.contains("l2-second") && eventBytes(directory) == before,
            "The desktop did not restore the selected committed source without modifying the archive.");
}
}

void exerciseOutputArchive(Workbench& host, const QString& workspace, OutputArchivePhase phase)
{
    const auto archive = getArchive(host);
    switch (phase) {
    case OutputArchivePhase::HistorySeed: seedHistory(host, workspace, archive); break;
    case OutputArchivePhase::HistoryRead: readHistory(workspace, archive); break;
    case OutputArchivePhase::PublicationSeed: seedPublication(host, workspace, archive); break;
    case OutputArchivePhase::PublicationRead: readPublication(workspace, archive); break;
    }
}
