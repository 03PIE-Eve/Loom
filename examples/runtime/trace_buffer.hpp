/** @file trace_buffer.hpp
 * @brief 用一个有界追踪缓冲演示同代调整容量，供独立 SDK 示例与配置会话共用。
 */
#pragma once
#include <plugin_runtime/event.hpp>
#include <charconv>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace trace_demo {
namespace pr = plugin_runtime;
inline const pr::EventKey input{"trace.input"};
inline const pr::ServiceKey output{"trace.output"};

/** @brief 仅容量可以原位变动，模式的增加、删除或切换均需要新代。 */
struct Settings {
    std::size_t maxRecords;
    std::string mode;
};

/** @brief 只接受本示例的规范配置文本。工作区的 YAML 解析与键排序由 Loader 完成。 */
inline pr::Result<Settings> parse(std::string_view text)
{
    using Result = pr::Result<Settings>;
    const auto invalid = [] {
        return Result::failure(pr::makeError(pr::ErrorCode::ConfigInvalid,
                                             "expected maxRecords 1..512 and optional mode full or brief"));
    };
    constexpr std::string_view prefix = R"({"maxRecords":)";
    if (text.substr(0, prefix.size()) != prefix) return invalid();
    text.remove_prefix(prefix.size());
    if (text.empty() || text.front() == '0') return invalid();
    std::size_t limit = 0;
    const auto number = std::from_chars(text.data(), text.data() + text.size(), limit);
    if (number.ec != std::errc{} || limit == 0 || limit > 512) return invalid();
    text.remove_prefix(static_cast<std::size_t>(number.ptr - text.data()));
    if (text == "}") return Result::success({limit, {}});
    if (text == R"(,"mode":"full"})") return Result::success({limit, "full"});
    if (text == R"(,"mode":"brief"})") return Result::success({limit, "brief"});
    return invalid();
}

/** @brief 目录在接受新目标前使用与插件一致的字段及范围检查。 */
inline pr::Result<void> validate(const std::string& config)
{
    const auto parsed = parse(config);
    return parsed.hasValue() ? pr::Result<void>::success() : pr::Result<void>::failure(parsed.error());
}

/** @brief 准备期间复制独立队列，舍弃早期记录后再交给 Core 一次切换。 */
struct History {
    Settings settings;
    std::deque<int> rows;
};

/** @brief 对外服务身份在更新前后保持不变，每次调用固定一份当前值。 */
class Buffer {
public:
    /** @brief 只持有本代的配置单元，不固定激活时的队列。 */
    explicit Buffer(pr::ConfigCell<History> cell) : cell_(std::move(cell)) {}

    /** @brief 返回生效的记录数上限。 */
    std::size_t capacity() const { return snapshot()->settings.maxRecords; }

    /** @brief 按写入顺序返回记录副本，调用方不借用队列。 */
    std::vector<int> records() const
    {
        const auto history = snapshot();
        return {history->rows.begin(), history->rows.end()};
    }

private:
    /** @brief 过期或被冻结的代次拒绝访问，避免把空指针误读成空历史。 */
    std::shared_ptr<const History> snapshot() const
    {
        const auto current = cell_.read();
        if (!current) throw std::runtime_error("trace buffer unavailable");
        return current;
    }

    pr::ConfigCell<History> cell_;
};

/** @brief 每次激活仅订阅一次。可选的准备检查必须只读，失败时拒绝本次变更。 */
inline pr::Runtime plugin(const pr::EventBus<int>& events, std::function<pr::Result<void>()> check = {})
{
    return pr::Runtime([events, check = std::move(check)](pr::Context ctx) {
        auto initial = parse(ctx.config());
        if (!initial.hasValue()) return pr::failedTask(initial.error());
        auto bound = ctx.bindConfig<History>({std::move(initial).value(), {}},
            [check](const History& current, const std::string&, const std::string& next) {
                using Result = pr::Result<History>;
                auto parsed = parse(next);
                if (!parsed.hasValue()) return Result::failure(parsed.error());
                if (parsed.value().mode != current.settings.mode)
                    return Result::failure(pr::makeError(pr::ErrorCode::ConfigInvalid, "mode requires restart"));
                if (check) {
                    auto allowed = check();
                    if (!allowed.hasValue()) return Result::failure(allowed.error());
                }
                History candidate{std::move(parsed).value(), current.rows};
                while (candidate.rows.size() > candidate.settings.maxRecords) candidate.rows.pop_front();
                return Result::success(std::move(candidate));
            });
        if (!bound.hasValue()) return pr::failedTask(bound.error());
        auto listener = events.on(ctx, input, [cell = bound.value()](const int& id) {
            using Decision = pr::EventDecision<int>;
            const auto history = cell.read();
            if (!history)
                return pr::Result<Decision>::failure(pr::makeError(pr::ErrorCode::StaleContext, "trace unavailable"));
            history->rows.push_back(id);
            if (history->rows.size() > history->settings.maxRecords) history->rows.pop_front();
            return pr::Result<Decision>::success(Decision::Continue());
        });
        if (!listener.hasValue()) return pr::failedTask(listener.error());
        auto published = ctx.provide(output, std::make_shared<Buffer>(bound.value()));
        return published.hasValue() ? pr::completedTask() : pr::failedTask(published.error());
    }, {}, {pr::ServiceOutput::of<Buffer>(output)});
}
} // namespace trace_demo
