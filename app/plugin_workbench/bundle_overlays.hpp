#pragma once
#include "product_profile.hpp"
#include <QDir>
#include <QLockFile>
#include <memory>

namespace plugin_runtime::workbench {
struct BundledUpdateSetup;
enum class BundleLaunch { Trial, Confirmed, Installer };

/** @brief 只读观察到的覆盖包引用，正式启动时仍需重新校验。 */
struct BundleOverlayState {
    QJsonObject confirmed, pending;
    bool testing = false;
};

class BundleOverlays final {
public:
    BundleOverlays(const QString& data, const QString& installation, QString contract);
    void useProductPlugins(const ProductPlugins& plugins) { plugins_ = plugins; }
    Result<void> stage(const BundledUpdateSetup& setup, const extensions::Package& current);
    Result<QVector<extensions::Package>> select(BundleLaunch requested);
    Result<void> confirm();
    // True allows the recovery process to try the remaining candidates.
    Result<bool> reject(const QString& failedModule = {});
    Result<void> defer();
    BundleLaunch selected() const { return selected_; }
    bool isTrying(const QString& module) const
    {
        return selected_ == BundleLaunch::Trial && inUse_.pending.contains(module);
    }
    QString failedModule() const { return failedModule_; }
    const QJsonObject& messages() const { return messages_; }
    /** @brief 读取已有覆盖包状态，不占用试用锁，不写入文件。 */
    Result<BundleOverlayState> state() const;
private:
    Result<ProductPlugins> configuredPlugins() const;
    Result<void> save(const BundleOverlayState& state) const;
    Result<extensions::Package> inspect(const ProductPlugin& slot, const QString& digest, QJsonObject* english = nullptr) const;
    bool compatible(const ProductPlugin& slot, const extensions::Package& package, const QString& digest) const;
    QString candidateDirectory(const ProductPlugin& slot, const QString& digest) const;
    QDir installation_, root_;
    std::optional<ProductPlugins> plugins_;
    QString contract_;
    BundleLaunch selected_ = BundleLaunch::Installer;
    BundleOverlayState inUse_;
    QString failedModule_;
    QJsonObject messages_;
    std::unique_ptr<QLockFile> trialLock_;
};
}
