/** @file session_close_p.hpp
 * @brief 工作台在不可逆关闭前固定期望配置并等待持久化。
 */
#pragma once
#include <plugin_runtime/loader/session.hpp>

namespace plugin_runtime::loader::detail {
struct SessionCloseControl;

/** @brief owner 独占的准备令牌；释放未提交的令牌会重新开放会话。 */
class SessionClosePreparation {
public:
    /** @brief owner 同步关门并请求保存当前修订；已有变更或替换时返回冲突。 */
    static Result<SessionClosePreparation> begin(ConfigurationSession& session);
    /** @brief 在 owner 线程转移令牌，移出的对象不再持有门禁。 */
    SessionClosePreparation(SessionClosePreparation&&) noexcept;
    /** @brief 在 owner 线程释放令牌。未提交时不会启动配置清理。 */
    ~SessionClosePreparation();
    /** @brief 返回固定修订的保存回执；任意线程可观察任务。 */
    Task<void> saved() const;
    /** @brief owner 验证最终保存后在同一栈启动不可逆的 Session 关闭。 */
    Result<Task<void>> commit();

private:
    /** @brief 保存和清理共享同一会话及 owner 门禁。 */
    explicit SessionClosePreparation(std::unique_ptr<SessionCloseControl> control);
    std::unique_ptr<SessionCloseControl> control_;
};
} // namespace plugin_runtime::loader::detail
