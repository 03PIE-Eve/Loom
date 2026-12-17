/** @file registration.hpp
 * @brief 为自定义服务的长期注册绑定调用者、唯一注册号和异步撤销屏障。
 */
#pragma once

#include <plugin_runtime/instance.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace plugin_runtime {
/** @brief 在调用者的作用域内先登记撤销，再同步安装。所有回调及准入检查均在 owner 线程执行。
 * @param owner 实际使用注册项的插件上下文，提供者应先核对调度器归属。
 * @param label 诊断时区分注册项的标签。
 * @param install 保存注册号与准入谓词。每次进入业务回调前须重查谓词，安装完成前始终拒绝。
 * @param withdraw 即使安装失败也执行。仅删除匹配本次注册号的条目，返回覆盖所有在途回调的任务。
 * @return 登记成功后通过 EffectToken::ready 观察安装结果，提前撤销使用 EffectToken::close。
 */
inline Result<EffectToken> registerOwned(const Context& owner, std::string label,
                                         std::function<Result<void>(OperationId, std::function<bool()>)> install,
                                         std::function<Task<void>(OperationId)> withdraw)
{
    if (!install || !withdraw)
        return Result<EffectToken>::failure(makeError(ErrorCode::InvalidArgument, "registration callbacks required"));
    return owner.effect(
        [context = owner, install = std::move(install), withdraw = std::move(withdraw)](EffectSetupContext setup) mutable {
            const auto id = allocateOperationId();
            auto gate = std::make_shared<std::optional<Context>>();
            auto added = setup.addCleanup([id, gate, withdraw = std::move(withdraw)] {
                gate->reset();
                return withdraw(id);
            });
            if (!added.hasValue())
                return failedTask(added.error());
            auto installed = install(id, [gate, cancellation = setup.cancellation()] {
                return !cancellation.isCancellationRequested() && *gate && (*gate)->identity().hasValue();
            });
            if (!installed.hasValue())
                return failedTask(installed.error());
            if (setup.cancellation().isCancellationRequested())
                return failedTask(makeError(ErrorCode::OperationCancelled, "registration cancelled during install"));
            gate->emplace(std::move(context));
            return completedTask();
        },
        std::move(label));
}
} // namespace plugin_runtime
