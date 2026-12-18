/** @file session_writer.hpp
 * @brief 为配置会话测试提供可控制提交时机和外部冲突的内存文件。
 */
#pragma once
#include <plugin_runtime/loader/store.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace plugin_runtime::testing {
/** @brief 只模拟文件回执，不代替 Qt 真实文件测试；版本为合法形状的受控值。 */
struct SessionWriter final : loader::IConfigurationWriter {
    loader::ConfigurationFileSnapshot disk{{"memory/config.yaml", false, {}}, {}};
    std::function<void()> onCommit;
    bool hold = false;
    std::optional<Promise<loader::ConfigurationFileCommit>> pending;
    std::shared_ptr<const loader::ValidatedCandidate> target;
    loader::ConfigurationFileVersion base;
    int calls = 0;
    /** @brief 完成时比较基线，不因目标已接受就覆盖外部文件。 */
    void complete()
    {
        if (base.exists != disk.version.exists || base.sha256 != disk.version.sha256) {
            pending->resolve(
                {loader::FileCommitOutcome::Conflict, disk, makeError(ErrorCode::ConfigConflict, "external edit")});
            return;
        }
        disk = {{disk.version.path, true, std::string(64, static_cast<char>('a' + calls % 5))},
                target->source().normalizedYaml()};
        pending->resolve({loader::FileCommitOutcome::Committed, disk, {}});
    }
    /** @brief 显式 gate 允许保存与后续目标并存，保存时不检查运行成功。 */
    Task<loader::ConfigurationFileCommit> commit(std::shared_ptr<const loader::ValidatedCandidate> value,
                                                 loader::ConfigurationFileVersion expected) override
    {
        ++calls;
        target = std::move(value);
        base = std::move(expected);
        pending.emplace();
        auto hook = std::exchange(onCommit, {});
        if (hook)
            hook();
        if (!hold)
            complete();
        return pending->task();
    }
};
} // namespace plugin_runtime::testing
