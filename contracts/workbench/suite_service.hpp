/** @file suite_service.hpp
 * @brief 预装角色可探测的组合管理能力。桌面只传入选择，权限和执行顺序由宿主决定。
 */
#pragma once
#include "lifecycle_types.hpp"
#include <QStringList>
#include <QVector>

namespace plugin_runtime::workbench {
/** @brief 文件夹成员是展示范围，只有 selected 中的身份允许改变。 */
struct SuiteRequest {
    host::Action action = host::Action::Disable;
    QStringList members, selected;
};

/** @brief 受保护、未知及已由其他来源接管的成员只读。 */
enum class SuiteReason {
    Ready, Already, Protected, Unknown, Independent, OtherWorkspace, Shared, InUse, Dependency, Conflict, Busy
};

/** @brief 保留行也列出实际动作和原因，避免将停用本地实例表示为全局卸载。 */
struct SuiteMember {
    QString moduleId, version, root, related;
    SuiteReason reason = SuiteReason::Unknown;
    host::Action action = host::Action::Disable;
    /** @brief 共享包仅能停用当前工作区，其他保留原因均不授予写权限。 */
    bool selectable() const { return reason == SuiteReason::Ready || reason == SuiteReason::Shared; }
};

/** @brief 只有勾选集能安全执行时才签发确认摘要。 */
struct SuiteReview {
    QVector<SuiteMember> members;
    QStringList order;
    QString fingerprint;
};

/** @brief 仅在宿主线程共享。停止请求阻止下一步，已提交步骤仍等待真实结算。 */
struct SuiteProgress {
    QStringList completed;
    QString current;
    bool stop = false;
};

/** @brief 与现有会话独立的私有接口，不向业务插件提供操作能力。 */
class SuiteService {
public:
    /** @brief 服务生命周期由原发布者管理。 */
    virtual ~SuiteService() = default;
    /** @brief 返回经宿主核验的顺序、范围与保留原因。 */
    virtual Result<SuiteReview> reviewSuite(const SuiteRequest& request) const = 0;
    /** @brief 按已确认影响范围逐项提交，停止或失败时保留完成项。 */
    virtual Task<void> applySuite(SuiteRequest request, QString fingerprint, std::shared_ptr<SuiteProgress> progress) = 0;
};
}
