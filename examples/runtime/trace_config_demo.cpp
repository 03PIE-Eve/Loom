/** @file trace_config_demo.cpp
 * @brief 从独立 Core 工程验证追踪缓冲的缩容、扩容、拒绝输入与监听器清理。
 */
#include "trace_buffer.hpp"
#include <plugin_runtime/testing/fixture.hpp>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace plugin_runtime;

/** @brief 始终使用最初取得的服务引用，验证受限原位更新不会重建订阅。 */
int main()
{
    try {
        testing::Fixture app;
        EventBus<int> events(app.scheduler);
        events.declare(trace_demo::input, EventMode::Emit).value();
        const auto runtime = app.kernel.registerRuntime("trace", trace_demo::plugin(events)).value();
        const auto instance = app.kernel.mount(runtime, R"({"maxRecords":512})").value();
        app.drain().value();
        const auto initial = instance.snapshot().value();
        const auto activation = instance.whenActiveAfter().tryResult();
        if (!activation || !activation->hasValue()) throw std::runtime_error("trace did not activate");
        const auto& context = activation->value();
        const auto trace = app.kernel.services().find<trace_demo::Buffer>(trace_demo::output).value();
        for (int id = 1; id <= 12; ++id) events.emit(trace_demo::input, id).value();

        const auto expect = [&](std::size_t limit, ConfigRevision revision, const std::vector<int>& rows) {
            const auto current = instance.snapshot().value();
            if (current.epoch != initial.epoch || current.revision != revision ||
                events.snapshot().value().liveListeners != 1)
                throw std::runtime_error("unexpected epoch, revision or listener count");
            trace.withService([&](const trace_demo::Buffer& buffer) {
                if (buffer.capacity() != limit || buffer.records() != rows)
                    throw std::runtime_error("unexpected trace history");
            }).value();
        };
        const auto apply = [&](const std::string& config, ConfigRevision revision) {
            const auto operation = instance.updateInPlace(config, revision).value();
            app.drain().value();
            const auto settled = operation.target.tryResult();
            if (!settled || !settled->hasValue() || settled->value().outcome != StableOutcome::Active ||
                settled->value().epoch != initial.epoch || settled->value().revision != operation.revision ||
                operation.revision != revision + 1)
                throw std::runtime_error("update did not commit");
        };
        expect(512, initial.revision, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});
        apply(R"({"maxRecords":4})", initial.revision);
        expect(4, initial.revision + 1, {9, 10, 11, 12});
        apply(R"({"maxRecords":8})", initial.revision + 1);
        expect(8, initial.revision + 2, {9, 10, 11, 12});
        for (const auto* invalid : {R"({"maxRecords":0})", R"({"maxRecords":513})", R"({"maxRecords":4.5})",
                                    R"({"maxRecords":2,"mode":"brief"})"}) {
            const auto rejected = instance.updateInPlace(invalid, initial.revision + 2);
            if (rejected.hasValue() || rejected.error().code != ErrorCode::ConfigInvalid)
                throw std::runtime_error("invalid or mixed update accepted");
            expect(8, initial.revision + 2, {9, 10, 11, 12});
        }
        const auto running = context.runningConfig().value();
        if (context.config() != R"({"maxRecords":512})" || running.config != R"({"maxRecords":8})" ||
            running.revision != initial.revision + 2)
            throw std::runtime_error("captured and effective configurations diverged unexpectedly");
        events.emit(trace_demo::input, 13).value();
        expect(8, running.revision, {9, 10, 11, 12, 13});
        for (int id = 14; id <= 18; ++id) events.emit(trace_demo::input, id).value();
        expect(8, running.revision, {11, 12, 13, 14, 15, 16, 17, 18});
        app.finish().value();
        if (events.snapshot().value().liveListeners) throw std::runtime_error("listener survived shutdown");
        std::cout << "Trace epoch " << initial.epoch << ": 512 -> 4 -> 8, retained 9..12, listener closed\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
