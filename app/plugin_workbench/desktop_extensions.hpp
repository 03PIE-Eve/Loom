/** @file desktop_extensions.hpp
 * @brief 宿主保留桌面订阅，管理器换代时撤销并重新接入本代控制入口。
 */
#pragma once
#include "desktop_contract.hpp"
#include "workspace_extension_contract.hpp"
#include <algorithm>
#include <utility>

namespace plugin_runtime::workbench {
/** @brief 单写线程上的转发器。桌面不保存管理器的对象或租约，停用期间调用立即失败。 */
class DesktopExtensions final : public std::enable_shared_from_this<DesktopExtensions> {
    using Observer = std::function<void()>;
    ExtensionControlsHandle current_;
    std::optional<ServiceRef<WorkspaceExtensionSession>> session_;
    std::shared_ptr<void> subscription_;
    std::vector<std::weak_ptr<Observer>> observers_;

    /** @brief 动作和查询应给出明确的离线原因。 */
    static ErrorInfo unavailable()
    {
        return makeError(ErrorCode::DependencyMissing, "Workspace extensions are offline.");
    }

    /** @brief 同步操作不返回错误的空清单。 */
    template<class T> static Result<T> offline(Result<T>*) { return Result<T>::failure(unavailable()); }
    /** @brief 异步操作离线时也给出已结算的回执。 */
    template<class T> static Task<T> offline(Task<T>*)
    {
        Promise<T> result;
        result.reject(unavailable());
        return result.task();
    }
    /** @brief 未提供更新查询时不展示可用更新。 */
    static std::optional<ui::ExtensionRelease> offline(std::optional<ui::ExtensionRelease>*) { return {}; }
    /** @brief 无已完成的更新时不展示结果。 */
    static QString offline(QString*) { return {}; }

    /** @brief 每次重新选取当前提供者，回调可重入撤销。 */
    template<class R, class... Args>
    std::function<R(Args...)> forward(std::function<R(Args...)> ui::ExtensionControls::* member)
    {
        return [weak = weak_from_this(), member](Args... args) -> R {
            const auto owner = weak.lock();
            const auto provider = owner ? owner->current_ : nullptr;
            if (provider && ((*provider).*member))
                return ((*provider).*member)(std::forward<Args>(args)...);
            return offline(static_cast<R*>(nullptr));
        };
    }
    /** @brief 即使管理器长期没有变化，反复重建窗口也不会积累失效的弱引用。 */
    void prune()
    {
        observers_.erase(std::remove_if(observers_.begin(), observers_.end(),
            [](const auto& observer) { return observer.expired(); }), observers_.end());
    }
    /** @brief 以弱快照隔离订阅者的重入、取消和异常。 */
    void notify()
    {
        prune();
        const auto snapshot = observers_;
        for (const auto& entry : snapshot) {
            if (const auto observer = entry.lock()) {
                try { (*observer)(); }
                catch (...) { /* 一个视图失效不阻止其余视图收回入口。 */ }
            }
        }
    }

public:
    /** @brief 仅在启动时建立稳定代理和会话访问入口。 */
    void attach(DesktopBootstrap& bootstrap)
    {
        auto controls = std::make_shared<ui::ExtensionControls>();
        controls->list = forward(&ui::ExtensionControls::list);
        controls->preview = forward(&ui::ExtensionControls::preview);
        controls->apply = forward(&ui::ExtensionControls::apply);
        controls->installReviewed = forward(&ui::ExtensionControls::installReviewed);
        controls->outputSources = forward(&ui::ExtensionControls::outputSources);
        controls->findGitHub = forward(&ui::ExtensionControls::findGitHub);
        controls->previewGitHub = forward(&ui::ExtensionControls::previewGitHub);
        controls->checkUpdates = forward(&ui::ExtensionControls::checkUpdates);
        controls->availableUpdate = forward(&ui::ExtensionControls::availableUpdate);
        controls->preparePlatformUpdate = forward(&ui::ExtensionControls::preparePlatformUpdate);
        controls->installPlatformUpdate = forward(&ui::ExtensionControls::installPlatformUpdate);
        controls->platformUpdateResult = forward(&ui::ExtensionControls::platformUpdateResult);
        controls->observe = [weak = weak_from_this()](Observer callback) -> std::shared_ptr<void> {
            const auto owner = weak.lock();
            if (!owner || !callback) return {};
            auto token = std::make_shared<Observer>(std::move(callback));
            owner->prune();
            owner->observers_.push_back(token);
            return token;
        };
        bootstrap.extensions = std::move(controls);
        bootstrap.extensionSession = [weak = weak_from_this()] {
            using Access = Result<ServiceRef<WorkspaceExtensionSession>>;
            const auto owner = weak.lock();
            return owner && owner->session_ ? Access::success(*owner->session_) : Access::failure(unavailable());
        };
    }
    /** @brief 先撤销旧订阅，再更新会话和动作，最后通知仍存活的视图。 */
    void bind(ExtensionControlsHandle controls, std::optional<ServiceRef<WorkspaceExtensionSession>> session)
    {
        subscription_.reset();
        current_ = std::move(controls);
        session_ = std::move(session);
        if (current_ && current_->observe) {
            subscription_ = current_->observe([weak = weak_from_this()] {
                if (auto owner = weak.lock()) owner->notify();
            });
        }
        notify();
    }
};
} // namespace plugin_runtime::workbench
