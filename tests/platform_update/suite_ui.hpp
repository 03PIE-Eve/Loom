/** @file suite_ui.hpp
 * @brief 在隔离的新档案中通过真实 Ela 菜单确认操作，覆盖桌面、管理器 DLL 到宿主的整条路径。
 */
#pragma once
#include "lifecycle_types.hpp"
#include "desktop_text.hpp"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace plugin_runtime::workbench::test {
/** @brief 等待真实控件或回执，超时报告未满足的条件。 */
template<class Predicate> void until(const char* phase, Predicate ready)
{
    QElapsedTimer timer;
    timer.start();
    while (!ready()) {
        if (timer.elapsed() > 15000) throw std::runtime_error(phase);
        QEventLoop loop;
        QTimer::singleShot(10, &loop, &QEventLoop::quit);
        loop.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

/** @brief 通过控件标识读取本次窗口，不使用坐标或当前屏幕上的其他应用。 */
template<class T> T* control(QObject* window, const char* name)
{
    auto* widget = window ? window->findChild<T*>(name) : nullptr;
    if (!widget) throw std::runtime_error(name);
    return widget;
}

/** @brief 仅操作随机测试档案中的两个已确认模块。归档截图只包含测试对话框。 */
inline void confirm(const QDir& output, const QStringList& members, host::Action action,
                    const std::function<void()>& verifyAdmission)
{
    QPointer<QWidget> owner;
    until("missing app layout", [&] {
        for (auto* window : QApplication::topLevelWidgets())
            if (window->isVisible() && window->findChild<QAction*>("PluginRuntimeAppLayout")) owner = window;
        return !owner.isNull();
    });
    auto* layout = control<QAction>(owner, "PluginRuntimeAppLayout");
    layout->setData(QJsonObject{{"Suite", QJsonArray::fromStringList(members)}});
    layout->setChecked(true);
    until("no installed folder", [&] { return owner && owner->findChild<QAbstractButton*>("PluginRuntimeAppFolder"); });
    auto* manage = control<QAbstractButton>(owner, "PluginRuntimeManageFolder");
    if (!manage->isVisible()) control<QAbstractButton>(owner, "PluginRuntimeAppFolder")->click();
    manage->click();
    QPointer<QMenu> menu;
    for (auto* item : owner->findChildren<QMenu*>("PluginRuntimeAppActions"))
        if (item->isVisible()) menu = item;
    control<QAction>(menu, "PluginRuntimeManageSuite")->trigger();
    if (menu) menu->close();
    QPointer<QDialog> dialog;
    until("no suite review", [&] {
        for (auto* widget : QApplication::topLevelWidgets())
            if (widget->isVisible() && widget->objectName() == "PluginRuntimeSuiteReview")
                dialog = qobject_cast<QDialog*>(widget);
        return !dialog.isNull();
    });
    auto* group = control<QAbstractButton>(dialog, "PluginRuntimeSuiteMode")->group();
    auto* mode = group ? group->button(static_cast<int>(action)) : nullptr;
    if (!mode) throw std::runtime_error("missing operation");
    mode->click();
    auto* submit = control<QAbstractButton>(dialog, "PluginRuntimeSuiteApply");
    if (submit->isEnabled()) throw std::runtime_error("unexpected preselection");
    control<QAbstractButton>(dialog, "PluginRuntimeSuiteSelect")->click();
    auto unmatched = members;
    for (const auto* row : dialog->findChildren<QCheckBox*>("PluginRuntimeSuiteMember"))
        if (!row->isChecked() || !unmatched.removeOne(row->property("PluginRuntimeExtensionId").toString()))
            throw std::runtime_error("unexpected selection");
    if (!unmatched.isEmpty() || !submit->isEnabled()) throw std::runtime_error("missing suite approval");
    const auto name = action == host::Action::Enable ? "enable" : action == host::Action::Disable ? "disable" : "remove";
    const auto capture = [&](const QString& phase) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        if (!dialog || !output.mkpath(".") || !dialog->grab().save(output.filePath(name + phase + ".png")))
            throw std::runtime_error("missing review evidence");
    };
    capture("-review");
    submit->click();
    verifyAdmission();
    // 进度可能先到达总数，任务结算后按钮才从停止变为关闭。
    until("no confirmed desktop receipt", [&] {
        auto* close = control<QAbstractButton>(dialog, "PluginRuntimeSuiteClose");
        return close->isEnabled() && close->text() == desktopText("extensions.suiteClose");
    });
    const auto total = desktopText("extensions.suiteTotals").arg(members.size()).arg(members.size());
    capture("-done");
    const auto* summary = control<QLabel>(dialog, "PluginRuntimeSuiteSummary");
    if (summary->text() != total) {
        std::cerr << "SUITE expected=" << total.toStdString() << " result=" << summary->text().toStdString()
                  << " detail=" << summary->toolTip().toStdString() << '\n';
        for (const auto* row : dialog->findChildren<QLabel*>("PluginRuntimeSuiteStatus"))
            std::cerr << "SUITE row=" << row->text().toStdString() << '\n';
        throw std::runtime_error("incomplete suite receipt");
    }
    control<QAbstractButton>(dialog, "PluginRuntimeSuiteClose")->click();
    until("review did not close", [&] { return !dialog || !dialog->isVisible(); });
}
} // namespace plugin_runtime::workbench::test
