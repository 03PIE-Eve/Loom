#pragma once
#include <plugin_runtime/result.hpp>
#include <QTemporaryDir>
#include <memory>

namespace plugin_runtime::workbench {
struct PlatformUpdateSetup;

bool managedPlatformUpdateAvailable();

class PlatformUpdateHandoff final {
public:
    static Result<std::unique_ptr<PlatformUpdateHandoff>> stage(const PlatformUpdateSetup& setup);
    Result<void> launch(const QString& workspace, const QString& manifest, bool safeDesktop);
private:
    PlatformUpdateHandoff(const QString& folder, QString version, QString digest);
    QTemporaryDir staging_;
    QString version_, digest_;
};

class UpdatedWorkspace final {
public:
    UpdatedWorkspace(const QString& ready, const QString& failed, const QString& recovery, const QString& version);
    ~UpdatedWorkspace();
    UpdatedWorkspace(const UpdatedWorkspace&) = delete;
    UpdatedWorkspace& operator=(const UpdatedWorkspace&) = delete;
    bool notifyReady();
    void notifyFailure();
    /** @brief 新助手收到恢复回执。旧助手继续通过原失败事件结束等待。 */
    void notifyRecovery();
    bool active() const { return ready_ && failed_; }
private:
    /** @brief 只有实际发出的事件才消费一次性回执。 */
    bool signal(void* event);
    void* ready_ = nullptr;
    void* failed_ = nullptr;
    void* recovery_ = nullptr;
    bool settled_ = false;
};
}
