/** @file host_services_p.hpp
 * @brief 原生服务使用 Core 绑定、committed 租约及宿主值，不向 DLL 暴露 C++ 对象。
 */
#pragma once
#include "host_p.hpp"

namespace plugin_runtime::module::detail {
/** @brief 原生服务和 effect 准入共用同一 Core 错误映射。 */
PluginRuntimeStatus statusOf(const ErrorInfo&);
struct NativeBinding;
struct NativeCommit;
struct HostOperation;
struct NativeServiceEndpoint : std::enable_shared_from_this<NativeServiceEndpoint> {
    std::weak_ptr<NativeInstanceControl> owner;
    PluginRuntimeHandle token = 0, effect = 0;
    ServiceMetadata metadata;
    ModuleLease lease;
    std::function<void()> retired;
    ~NativeServiceEndpoint();
    void detach();
};
struct NativeServices : std::enable_shared_from_this<NativeServices> {
    explicit NativeServices(std::weak_ptr<NativeInstanceControl> instance) : owner(std::move(instance)) {}
    static bool uses(const ServiceRegistry& registry, const std::shared_ptr<IScheduler>& scheduler);
    static bool same(const ServiceRegistry& first, const ServiceRegistry& second);
    Result<void> bind(const Context& context);
    PluginRuntimeStatus add(PluginRuntimeHandle effect, const PluginRuntimeServiceKeyV1* key, const PluginRuntimeServiceMetadataV1* metadata,
                     PluginRuntimeHandle token, PluginRuntimeHandle* output);
    PluginRuntimeStatus withdraw(PluginRuntimeHandle binding, PluginRuntimeRequestId* output);
    PluginRuntimeStatus invoke(const PluginRuntimeServiceKeyV1* key, std::uint32_t minor, PluginRuntimeBytesV1 capabilities,
                        PluginRuntimeBytesV1 method, PluginRuntimeBytesV1 payload, PluginRuntimeRequestId* output);
    void publishReady();
    Result<void> retirementAccess(std::optional<PluginRuntimeHandle> effect = {}) const;
    void retireAll();
    Task<void> retireEffect(PluginRuntimeHandle effect);
    bool busy() const;
    bool empty() const;
    void releaseConsumers();
    std::vector<BindingSnapshot> snapshot() const;
    std::size_t committed() const { return consumers.size(); }

private:
    std::weak_ptr<NativeInstanceControl> owner;
    std::optional<ServiceRegistry> managedIndex;
    std::map<PluginRuntimeHandle, std::shared_ptr<NativeBinding>> providers;
    std::map<ServiceKey, std::shared_ptr<NativeCommit>> consumers;
    bool released = false;
    ServiceRegistry& index();
    void retire(const std::shared_ptr<NativeBinding>& binding);
    void call(const std::shared_ptr<HostOperation>& operation);
};
} // namespace plugin_runtime::module::detail
