/** @file replacement.cpp
 * @brief 从实际 Kernel 所有权及同一服务图计算闭包，不执行或锁定运行资源。
 */
#include "kernel_p.hpp"
#include <algorithm>
#include <deque>
#include <set>

namespace plugin_runtime {
namespace {
ErrorInfo failure(ErrorCode code, const char* message, InstanceId instance = {})
{
    auto error = makeError(code, message);
    error.phase = "kernel.replacement.closure";
    if (instance.valid())
        error.instance = instance;
    return error;
}
} // namespace

Result<detail::KernelOwnership> detail::KernelControl::inspectOwnership() const
{
    using Output = Result<KernelOwnership>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(failure(ErrorCode::WrongThread, "ownership inspection requires owner thread"));
    KernelOwnership owned;
    for (const auto& instance : members(KernelView::Tree)) {
        const auto inspected = instance.snapshot();
        if (!inspected.hasValue())
            return Output::failure(inspected.error());
        const auto& value = inspected.value();
        const ReplacementMember member{value.instance, value.runtime, value.parent,
                                       value.epoch, value.revision, value.state};
        if (!owned.emplace(value.instance, OwnedInstance{instance, member, value.quarantined}).second)
            return Output::failure(failure(ErrorCode::DependencyCycle, "duplicate instance ownership", value.instance));
    }
    return Output::success(std::move(owned));
}

Result<detail::ReplacementSelection>
detail::KernelControl::selectReplacement(const std::vector<RuntimeId>& requested, bool captureInputs,
                                         const std::vector<InstanceId>& anchors, bool rebindSubscriptions) const
{
    using Output = Result<ReplacementSelection>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(failure(ErrorCode::WrongThread, "replacement closure requires owner thread"));
    if (closing_)
        return Output::failure(failure(ErrorCode::ContextClosing, "kernel closing"));
    if (!scheduler_->isOpen())
        return Output::failure(failure(ErrorCode::SchedulerClosed, "scheduler closed"));
    std::set<RuntimeId> selected;
    for (const auto id : requested) {
        const bool registered =
            std::any_of(runtimes_.begin(), runtimes_.end(), [id](const auto& item) { return item.second.id() == id; });
        if (!id.valid() || !registered || !selected.insert(id).second)
            return Output::failure(failure(ErrorCode::InvalidArgument, "invalid, duplicate or foreign runtime"));
    }
    if (selected.empty())
        return Output::failure(failure(ErrorCode::InvalidArgument, "replacement requires at least one runtime"));

    auto inspectedOwnership = inspectOwnership();
    if (!inspectedOwnership.hasValue())
        return Output::failure(inspectedOwnership.error());
    auto owned = std::move(inspectedOwnership).value();
    auto source = services_->dependencyGraph();
    if (!source.hasValue())
        return Output::failure(source.error());
    const auto& graph = source.value();
    std::map<InstanceId, const ServiceInstanceSnapshot*> declarations;
    std::map<ServiceKey, const ServiceBindingSnapshot*> bindings;
    for (const auto& item : graph.instances)
        declarations.emplace(item.instance, &item);
    for (const auto& item : graph.bindings)
        bindings.emplace(item.binding.key, &item);
    for (const auto& item : owned) {
        const auto declaration = declarations.find(item.first);
        if (declaration == declarations.end() || declaration->second->parent != item.second.member.parent)
            return Output::failure(
                failure(ErrorCode::ConfigConflict, "instance ownership changed during inspection", item.first));
    }

    // 索引中已存在的真实提供者优先；未绑定键保留所有潜在提供者，不臆测唯一来源。
    std::map<ServiceKey, std::set<InstanceId>> providers;
    for (const auto& item : graph.instances)
        if (owned.count(item.instance))
            for (const auto& key : item.outputs)
                if (!bindings.count(key))
                    providers[key].insert(item.instance);
    for (const auto& item : graph.bindings)
        if (item.managedProvider && owned.count(item.provider)) {
            providers[item.binding.key].insert(item.provider);
            owned.at(item.provider).blocked = owned.at(item.provider).blocked || item.binding.deliveryBlocked;
        }

    std::map<InstanceId, std::set<InstanceId>> dependents;
    for (const auto& item : graph.instances) {
        if (item.parent.valid())
            dependents[item.parent].insert(item.instance);
        for (const auto& key : item.dependencies)
            if (auto found = providers.find(key); found != providers.end())
                for (const auto id : found->second)
                    dependents[id].insert(item.instance);
    }
    // 保留未声明但实际已提交的消费者；原生编号不是托管或 Kernel 所有权证明。
    std::map<InstanceId, std::vector<ServiceConsumerSnapshot>> committed;
    for (const auto& item : graph.bindings)
        if (item.managedProvider && owned.count(item.provider)) {
            auto& list = committed[item.provider];
            list.insert(list.end(), item.consumers.begin(), item.consumers.end());
        }

    std::set<InstanceId> affected;
    // 连接只能跟随一个受审阅的根提供者。已发布输出的连接还须有可独立重绑的末端消费者。
    std::set<InstanceId> connections;
    std::unique_ptr<ReplacementSubscriptions> subscriptions;
    if (rebindSubscriptions) {
        subscriptions = std::make_unique<ReplacementSubscriptions>();
        const auto leaf = [&](InstanceId id) {
            const auto found = owned.find(id);
            if (found == owned.end() || !found->second.member.parent.valid() ||
                std::find(anchors.begin(), anchors.end(), id) != anchors.end())
                return false;
            const auto runtime = found->second.member.runtime;
            return std::none_of(runtimes_.begin(), runtimes_.end(),
                                [&](const auto& entry) { return entry.second.id() == runtime; }) &&
                   subscriptionLeaf(found->second.instance, owned);
        };
        for (const auto& rootEntry : owned) {
            if (!selected.count(rootEntry.second.member.runtime) || rootEntry.second.member.parent.valid()) continue;
            for (const auto id : dependents[rootEntry.first]) {
                if (!leaf(id)) continue;
                if (owned.at(id).member.parent == rootEntry.first) {
                    // 无法唯一定位原父实例时，仍需拥有者的完整重建协议。
                    const auto uniqueParent = std::count_if(owned.begin(), owned.end(), [&](const auto& item) {
                        return item.second.member.runtime == rootEntry.second.member.runtime;
                    }) == 1;
                    auto input = owned.at(id).instance.captureReplacementInput(rootEntry.first);
                    if (uniqueParent && input.outputs.empty() && input.dependencies.size() == 1 &&
                        input.config.empty() && input.additionalDependencies.empty() && input.revision == 1)
                        subscriptions->observers.emplace(
                            id, OwnedSubscription{rootEntry.second.member.runtime, std::move(input.realms),
                                                  std::move(input.dependencies.front())});
                    continue;
                }
                if (!declarations.at(id)->outputs.empty()) {
                    const auto& sinks = dependents[id];
                    // 尚未获得上游权限的连接没有活跃输出，即使还没有下游也可继续等待。
                    if (sinks.empty() && owned.at(id).member.state != InstanceState::Pending) continue;
                    if (!std::all_of(sinks.begin(), sinks.end(), [&](InstanceId sink) {
                            return leaf(sink) && declarations.at(sink)->outputs.empty();
                        }))
                        continue;
                    connections.insert(sinks.begin(), sinks.end());
                }
                connections.insert(id);
            }
        }
    }
    std::deque<InstanceId> queue;
    for (const auto id : anchors) {
        if (!id.valid() || !owned.count(id))
            return Output::failure(failure(ErrorCode::ConfigConflict, "logical owner is not a live Kernel member", id));
        if (affected.insert(id).second)
            queue.push_back(id);
    }
    for (const auto& item : owned)
        if (selected.count(item.second.member.runtime) && affected.insert(item.first).second) {
            queue.push_back(item.first);
        }
    while (!queue.empty()) {
        const auto id = queue.front();
        queue.pop_front();
        const auto& node = owned.at(id).member;
        // 订阅者继续归原父实例管理，其他子实例不得脱离祖先单独重建。
        if (node.parent.valid() && !connections.count(id) && affected.insert(node.parent).second) {
            if (!owned.count(node.parent))
                return Output::failure(
                    failure(ErrorCode::ConfigConflict, "owning ancestor is not controlled", node.parent));
            queue.push_back(node.parent);
        }
        if (owned.at(id).blocked)
            return Output::failure(failure(ErrorCode::SchedulerClosed, "affected resource delivery blocked", id));
        if (node.state == InstanceState::Loading || node.state == InstanceState::Unloading)
            return Output::failure(failure(ErrorCode::ContextClosing, "affected instance is transitioning", id));
        if (declarations.at(id)->publicationHeld)
            return Output::failure(failure(ErrorCode::ConfigConflict,
                                           "affected instance publication has not completed external delivery", id));
        for (const auto& consumer : committed[id]) {
            auto found = owned.find(consumer.instance);
            if (!consumer.managed || found == owned.end())
                return Output::failure(
                    failure(ErrorCode::ConfigConflict, "affected service has an external consumer", consumer.instance));
            if (found->second.member.epoch != consumer.epoch)
                return Output::failure(failure(ErrorCode::ConfigConflict,
                                               "committed consumer epoch differs from owned instance",
                                               consumer.instance));
            dependents[id].insert(consumer.instance);
        }
        for (const auto consumer : dependents[id]) {
            if (!owned.count(consumer))
                return Output::failure(failure(ErrorCode::ConfigConflict,
                                               "affected declaration or child is outside kernel ownership", consumer));
            if (affected.insert(consumer).second)
                queue.push_back(consumer);
        }
    }

    std::map<InstanceId, std::size_t> waiting;
    std::map<InstanceId, std::set<InstanceId>> upstream;
    std::set<InstanceId> ready;
    for (const auto id : affected) {
        std::size_t count = 0;
        for (const auto consumer : dependents[id])
            if (affected.count(consumer)) {
                ++count;
                upstream[consumer].insert(id);
            }
        waiting.emplace(id, count);
        if (count == 0)
            ready.insert(id);
    }
    ReplacementClosure result;
    result.runtimes.assign(selected.begin(), selected.end());
    while (!ready.empty()) {
        const auto id = *ready.begin();
        ready.erase(ready.begin());
        result.members.push_back(owned.at(id).member);
        result.stopOrder.push_back(id);
        for (const auto provider : upstream[id])
            if (--waiting.at(provider) == 0)
                ready.insert(provider);
    }
    if (result.members.size() != affected.size())
        return Output::failure(
            failure(ErrorCode::DependencyCycle, "replacement closure has a service/ownership cycle"));
    result.startOrder.assign(result.stopOrder.rbegin(), result.stopOrder.rend());
    ReplacementSelection selection{std::move(result), {}, {}, {}};
    for (const auto id : affected)
        selection.instances.emplace(id, owned.at(id).instance);
    selection.anchors = anchors;
    selection.subscriptions = std::move(subscriptions);
    if (captureInputs) {
        selection.inputs.reserve(selection.closure.members.size());
        for (const auto& member : selection.closure.members) {
            if (selection.keepsParent(member) ||
                (selection.subscriptions && selection.subscriptions->observers.count(member.instance))) continue;
            auto input = owned.at(member.instance).instance.captureReplacementInput(member.parent);
            const auto definition = std::find_if(runtimes_.begin(), runtimes_.end(), [&](const auto& entry) {
                return entry.second.id() == member.runtime;
            });
            if (definition != runtimes_.end())
                input.factory = definition->second;
            selection.inputs.push_back(std::move(input));
        }
    }
    for (const auto& output : providers)
        if (std::any_of(output.second.begin(), output.second.end(),
                        [&](InstanceId id) { return affected.count(id) != 0; }))
            selection.outputs.push_back(output.first);
    return Output::success(std::move(selection));
}
Result<ReplacementClosure> detail::KernelControl::replacementClosure(const std::vector<RuntimeId>& requested) const
{
    auto selection = selectReplacement(requested);
    return selection.hasValue() ? Result<ReplacementClosure>::success(std::move(selection).value().closure)
                                : Result<ReplacementClosure>::failure(selection.error());
}
} // namespace plugin_runtime
