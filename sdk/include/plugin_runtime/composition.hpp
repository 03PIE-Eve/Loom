/** @file composition.hpp
 * @brief 用现有子实例和提交租约组合局部服务依赖，无独立监听表。
 */
#pragma once
#include <plugin_runtime/instance.hpp>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace plugin_runtime {
/** @brief 保留接口类型的输入描述，激活前按完整服务契约统一检查。 */
template<class T> struct ServiceInput {
    ServiceKey key;
    std::uint32_t minimumMinor = 0;
    std::vector<std::string> capabilities{};

    /** @brief 将参数类型与声明类型绑定，避免另写一份依赖表。 */
    ServiceRequirement requirement() const { return ServiceRequirement::of<T>(key, minimumMinor, capabilities); }
};

namespace detail {
/** @brief 仅在全部已提交的引用都有效时交付，保留消费失败的原始诊断。 */
template<class F, class... T>
Task<void> callWithInputs(const F& activate, const Context& ctx, Result<ServiceRef<T>>... refs)
{
    for (const ErrorInfo* error : std::initializer_list<const ErrorInfo*>{
             (refs.hasValue() ? nullptr : &refs.error())...})
        if (error) return failedTask(*error);
    return activate(ctx, std::move(refs).value()...);
}

/** @brief 按入参声明顺序注入引用，解析域和去重交给同一个子代。 */
template<class... T>
Runtime::Activate bindInputs(std::function<Task<void>(Context, ServiceRef<T>...)> activate,
                             const ServiceInput<T>&... inputs)
{
    if (!activate) return {};
    return [activate = std::move(activate), inputs...](Context ctx) {
        return callWithInputs(activate, ctx, ctx.consume<T>(inputs.key)...);
    };
}
} // namespace detail

/** @brief 一次声明插件的类型化输入、激活函数与输出，仍使用 Runtime 原有的契约验证。
 * 回调接收 Context 及与输入顺序一致的引用，返回 Task<void>。可选增强在激活内单独注入。
 * @throws std::invalid_argument 重复、无效的固定声明或空激活函数。
 */
template<class F, class... T>
Runtime definePlugin(std::vector<ServiceOutput> outputs, F activate, ServiceInput<T>... inputs)
{
    using Start = std::function<Task<void>(Context, ServiceRef<T>...)>;
    return Runtime(detail::bindInputs(Start(std::move(activate)), inputs...),
                   {inputs.requirement()...}, std::move(outputs));
}

/** @brief 依赖齐备后在独立子代执行 activate(child, refs...)，返回值只表示子实例准入。
 * 每次提供者变更均由该子代排空旧资源。缺失依赖等待，契约不兼容须显式重试。
 * 子实例句柄可用于查询、重试或提前停止。丢弃句柄不停止子实例。
 */
template<class F, class... T>
Result<Instance> whenServices(const Context& owner, F activate, ServiceInput<T>... inputs)
{
    static_assert(sizeof...(T) > 0, "whenServices requires at least one service");
    using Start = std::function<Task<void>(Context, ServiceRef<T>...)>;
    auto start = detail::bindInputs(Start(std::move(activate)), inputs...);
    if (!start) return Result<Instance>::failure(makeError(ErrorCode::InvalidArgument, "empty service activation"));
    // 通过附加契约合并同键条件，避免 Runtime 固定声明中的重复键。
    return owner.inject(Runtime(std::move(start)), {}, {inputs.requirement()...});
}

/** @brief 同步通知一个可选服务的附着和撤销，服务缺席时不作首次通知。
 * 先登记撤销再附着。附着抛错仍会撤销，回调须能清除部分初始化的状态。
 * 需要异步清理或多个依赖时使用 whenServices 和子 Context。
 */
template<class T, class F>
Result<Instance> observeService(const Context& owner, ServiceKey key, F changed,
                                std::uint32_t minimumMinor = 0, std::vector<std::string> capabilities = {})
{
    using Value = std::optional<ServiceRef<T>>;
    static_assert(std::is_void_v<std::invoke_result_t<F&, Value>>, "service change callback must return void");
    auto notify = std::make_shared<std::function<void(Value)>>(std::move(changed));
    if (!*notify) return Result<Instance>::failure(makeError(ErrorCode::InvalidArgument, "empty service observer"));
    return whenServices(owner, [notify, label = key.name](Context child, ServiceRef<T> ref) {
        auto binding = child.effect([notify, ref](EffectSetupContext setup) {
            auto armed = setup.addCleanup([notify] {
                (*notify)(std::nullopt);
                return completedTask();
            });
            if (!armed.hasValue()) return failedTask(armed.error());
            (*notify)(ref);
            return completedTask();
        }, label);
        return binding.hasValue() ? binding.value().ready() : failedTask(binding.error());
    }, ServiceInput<T>{key, minimumMinor, std::move(capabilities)});
}
} // namespace plugin_runtime
