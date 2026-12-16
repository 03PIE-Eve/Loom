/** @file workspace_wake.hpp
 * @brief 同一 Windows 登录会话中的第二次启动仅请求显示已有工作区。
 */
#pragma once
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QWinEventNotifier>
#include <qt_windows.h>
#include <functional>
#include <memory>

namespace plugin_runtime::workbench {
/** @brief 自动复位事件只表达唤醒意图，不接收其他进程传入的命令、清单或路径。 */
class WorkspaceWake final {
public:
    /** @brief 按发行用户目录和工作区创建独立入口。首次启动在执行任何插件代码前取得入口。 */
    WorkspaceWake(const QString& profile, const QString& workspace)
    {
        const QFileInfo folder(workspace);
        const auto real = folder.canonicalFilePath();
        const auto path = QDir::cleanPath(real.isEmpty() ? folder.absoluteFilePath() : real);
        const auto identity = (QDir::cleanPath(profile) + QChar(0) + path).toCaseFolded().toUtf8();
        const auto id = QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex();
        const auto name = QStringLiteral("Local\\Workbench.Wake.") + QString::fromLatin1(id);
        const auto key = name.toStdWString();
        event_ = CreateEventW(nullptr, FALSE, FALSE, key.c_str());
        if (!event_) return;
        existing_ = GetLastError() == ERROR_ALREADY_EXISTS;
        if (!existing_) notifier_ = std::make_unique<QWinEventNotifier>(event_);
    }
    /** @brief 先撤销 Qt 观察，再关闭 Windows 句柄，重启前必须显式释放。 */
    ~WorkspaceWake()
    {
        notifier_.reset();
        if (event_) CloseHandle(event_);
    }
    /** @brief 事件和通知器由同一进程入口唯一拥有。 */
    WorkspaceWake(const WorkspaceWake&) = delete;
    /** @brief 禁止覆盖持有中的事件所有权。 */
    WorkspaceWake& operator=(const WorkspaceWake&) = delete;
    /** @brief 命名事件创建失败时不得默默并发打开同一工作区。 */
    bool valid() const { return event_ != nullptr; }
    /** @brief 已有宿主负责当前工作区。 */
    bool existing() const { return existing_; }
    /** @brief 后启动的进程只触发一次打开请求。 */
    bool signal() const { return existing_ && SetEvent(event_) != FALSE; }
    /** @brief 注册时已到达的唤醒请求由自动复位事件保留到 Qt 事件循环。 */
    void listen(std::function<void()> wake)
    {
        QObject::connect(notifier_.get(), &QWinEventNotifier::activated, notifier_.get(), std::move(wake));
    }
private:
    HANDLE event_ = nullptr;
    bool existing_ = false;
    std::unique_ptr<QWinEventNotifier> notifier_;
};
} // namespace plugin_runtime::workbench
