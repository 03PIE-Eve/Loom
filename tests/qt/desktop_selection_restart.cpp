/** @file desktop_selection_restart.cpp
 * @brief 在桌面选择已保存、试启动中和已确认三个窗口中断，核对两次真实冷启动。
 */
#include "desktop_selection.hpp"
#include "restart_process.hpp"
#include <QCryptographicHash>
#include <cstdlib>

namespace {
using plugin_runtime::workbench::DesktopSelection;
using restart_test::check;
const QString fallback = QStringLiteral("test.desktop.default");
const QString external = QStringLiteral("test.desktop.external");

/** @brief 直接读取偏好文件的摘要，并核实持久化选择和待确认标记。 */
void receipt(const DesktopSelection& selection, const QString& path, const QString& expected, bool pending)
{
    const auto state = selection.preference().value();
    check(state.module == expected && state.starting == pending, "unexpected desktop preference");
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "read desktop preference");
    const auto hash = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
    std::cout << " disk=" << hash.constData() << " selected=" << (expected == fallback ? "default" : "external")
              << " pending=" << pending << std::endl;
}

/** @brief 未确认的启动保留试用锁直接退出，下一进程须清除崩溃标记并回退一次。 */
void probe(const QDir& root, const QString& window, const QString& phase)
{
    const auto path = root.filePath("desktop-selection.json");
    DesktopSelection selection(root.path(), fallback);
    if (phase == "interrupt") {
        check(selection.request(external).hasValue(), "request desktop");
        if (window != "requested") {
            check(selection.begin(false).value() == external && selection.attemptedExternal(), "trial did not start");
            DesktopSelection competitor(root.path(), fallback);
            check(competitor.begin(false).value() == fallback && !competitor.request(fallback).hasValue(),
                  "second launcher modified a live trial");
            if (window == "confirmed") check(selection.confirm().hasValue(), "confirm desktop");
        }
        receipt(selection, path, external, window == "trial");
        std::_Exit(51);
    }
    const bool crashed = window == "trial" && phase == "recover";
    const auto expected = window == "trial" ? fallback : external;
    const auto before = selection.preference().value();
    check(before.module == (crashed ? external : expected) && before.starting == crashed, "incorrect startup marker");
    const auto marker = restart_test::markFile(path);
    check(selection.begin(true).value() == fallback && QFileInfo(path).lastModified() == marker,
          "safe start mutated desktop preference");
    check(selection.begin(false).value() == expected && selection.attemptedExternal() == (expected == external),
          "unexpected desktop after restart");
    check(selection.confirm().hasValue() && !selection.attemptedExternal(), "trial lock retained");
    if (expected == fallback && !crashed)
        check(QFileInfo(path).lastModified() == marker, "repeated desktop rollback");
    receipt(selection, path, expected, false);
}
}

/** @brief 每次只在隔离目录里读写桌面偏好。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try {
        restart_test::replay("desktop", {"requested", "trial", "confirmed"}, probe);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
