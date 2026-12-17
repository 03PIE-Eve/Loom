/** @file registration.cpp
 * @brief 验证调用方拥有长期注册，且提前关闭、安装失败和重入都不能遗留可调用入口。
 */
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/registration.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>

#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>

using namespace plugin_runtime;
using testing::FakeScheduler;

#define CHECK(expression) do { if (!(expression)) throw std::runtime_error(#expression); } while (false)

namespace {
/** @brief 提供者只保存注册号和准入检查，实际使用方决定注册的寿命。 */
struct Entry {
    OperationId id;
    std::function<bool()> active;
};

/** @brief 模拟在一次同步服务调用后仍然可见的命令表。 */
struct Commands : std::enable_shared_from_this<Commands> {
    std::map<std::string, Entry> entries;

    /** @brief 延迟到达的移除动作只能删除仍由原注册号占用的键。 */
    void remove(const std::string& key, OperationId id)
    {
        auto it = entries.find(key);
        if (it != entries.end() && it->second.id == id)
            entries.erase(it);
    }

    /** @brief 使用独立弱引用执行撤销，提供者本身由真实的消费租约保护。 */
    Result<EffectToken> subscribe(const Context& owner, std::string key, Task<void> drained)
    {
        return registerOwned(owner, "command." + key,
            [this, key](OperationId id, std::function<bool()> active) {
                CHECK(id.valid() && !active());
                entries.insert_or_assign(key, Entry{id, std::move(active)});
                return Result<void>::success();
            },
            [weak = weak_from_this(), key, drained](OperationId id) {
                if (auto table = weak.lock())
                    table->remove(key, id);
                return drained;
            });
    }
};

/** @brief 两个调用方共享提供者。旧代关门立即生效，已接受的异步工作排空后才能重启。 */
void independentOwners()
{
    auto scheduler = std::make_shared<FakeScheduler>();
    Kernel kernel(scheduler);
    auto commands = std::make_shared<Commands>();
    auto provider = kernel.services().stage({"commands"}, commands).value();
    provider.publish().value();
    Promise<void> inFlight;
    int starts = 0;
    auto clients = kernel.registerPlugin("client", [&](Context owner) {
        const auto name = owner.config();
        auto drained = name == "first" && ++starts == 1 ? inFlight.task() : completedTask();
        auto service = owner.consume<Commands>({"commands"}).value();
        std::optional<EffectToken> token;
        service.withService([&](Commands& table) {
            token.emplace(table.subscribe(owner, name, drained).value());
        }).value();
        return token->ready();
    }, {ServiceRequirement::of<Commands>({"commands"})}).value();
    auto first = kernel.mount(clients, "first").value();
    kernel.mount(clients, "second").value();
    scheduler->runUntilIdle().value();
    auto& entries = commands->entries;
    CHECK(entries.size() == 2 && entries.at("first").active() && entries.at("second").active());
    const auto old = entries.at("first");
    auto change = first.update("first", first.snapshot().value().revision).value();
    CHECK(!old.active() && entries.at("second").active());
    scheduler->runUntilIdle().value();
    CHECK(!change.target.isReady() && starts == 1 && entries.count("first") == 0);
    CHECK(provider.snapshot().value().committedLeases == 2);
    inFlight.resolve();
    scheduler->runUntilIdle().value();
    CHECK(change.target.tryResult()->value().outcome == StableOutcome::Active && starts == 2);
    CHECK(entries.at("first").id != old.id && !old.active());
    commands->remove("first", old.id);
    CHECK(entries.at("first").active());
    auto done = first.stop();
    scheduler->runUntilIdle().value();
    CHECK(done.tryResult()->value().quiescent && entries.size() == 1 && entries.at("second").active());
    CHECK(provider.snapshot().value().committedLeases == 1);
    auto closed = kernel.close();
    scheduler->runUntilIdle().value();
    CHECK(closed.tryResult()->value().quiescent && entries.empty());
    provider.retire().value();
    provider.release().value();
}

/** @brief 即使索引写入后才发现错误，也不能在异步清理前形成调用窗口。 */
void installationGuards()
{
    auto scheduler = std::make_shared<FakeScheduler>();
    std::optional<Context> owner;
    auto instance = Instance::mount(Runtime([&](Context current) {
        owner.emplace(current);
        return completedTask();
    }), scheduler);
    scheduler->runUntilIdle().value();
    int withdrawals = 0;
    std::optional<Entry> saved;
    auto withdraw = [&](OperationId id) {
        CHECK(id == saved->id && !saved->active());
        ++withdrawals;
        return completedTask();
    };
    auto failure = registerOwned(*owner, "failed", [&](OperationId id, std::function<bool()> active) {
        saved.emplace(Entry{id, std::move(active)});
        return Result<void>::failure(makeError(ErrorCode::ServiceConflict, "duplicate"));
    }, withdraw).value();
    CHECK(!saved->active() && withdrawals == 0);
    scheduler->runUntilIdle().value();
    CHECK(withdrawals == 1 && failure.ready().tryResult()->error().code == ErrorCode::ServiceConflict);
    CHECK(failure.close().tryResult()->value().quiescent);
    auto token = registerOwned(*owner, "early", [&](OperationId id, std::function<bool()> active) {
        saved.emplace(Entry{id, std::move(active)});
        return Result<void>::success();
    }, withdraw).value();
    scheduler->runUntilIdle().value();
    CHECK(saved->active());
    auto closed = token.close();
    CHECK(!saved->active() && withdrawals == 1);
    scheduler->runUntilIdle().value();
    CHECK(closed.tryResult()->value().quiescent && withdrawals == 2);
    auto stopped = registerOwned(*owner, "reentrant", [&](OperationId id, std::function<bool()> active) {
        saved.emplace(Entry{id, std::move(active)});
        instance.stop();
        return Result<void>::success();
    }, withdraw).value();
    CHECK(!saved->active());
    scheduler->runUntilIdle().value();
    CHECK(stopped.ready().tryResult()->error().code == ErrorCode::OperationCancelled);
    CHECK(withdrawals == 3 && stopped.close().tryResult()->value().quiescent && !saved->active());
    CHECK(instance.stop().tryResult()->value().quiescent);
}
} // namespace

/** @brief 分别核对跨服务使用与独立作用域中的异常路径。 */
int main()
{
    try {
        independentOwners();
        installationGuards();
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
