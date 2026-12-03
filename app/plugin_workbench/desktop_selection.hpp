/** @file desktop_selection.hpp
 * @brief Persist the requested desktop and guard a launch until its first visible window.
 */
#pragma once
#include <plugin_runtime/result.hpp>
#include <QString>
#include <memory>

class QLockFile;
namespace plugin_runtime::workbench {
/** @brief 从偏好文件读取的模块与上次启动标记。 */
struct DesktopPreference {
    QString module;
    bool starting = false;
};

class DesktopSelection final {
public:
    explicit DesktopSelection(QString directory, QString defaultModule = {});
    ~DesktopSelection();
    void useDefaultModule(QString module);
    Result<void> request(QString moduleId);
    Result<QString> requested() const;
    /** @brief 观察偏好和标记，不获取试用锁。 */
    Result<DesktopPreference> preference() const;
    Result<QString> begin(bool safe);
    Result<void> confirm();
    Result<void> recover();
    /** An orderly exit or unrelated workspace error leaves the requested desktop available to retry. */
    Result<void> defer();
    QString selected() const { return selected_; }
    bool attemptedExternal() const { return bool(trial_); }
private:
    Result<void> finish(bool succeeded);
    QString directory_;
    QString defaultModule_, selected_;
    std::unique_ptr<QLockFile> trial_;
};
}
