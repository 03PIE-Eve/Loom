/** @file runtime_log_sink.hpp
 * @brief 宿主诊断只借用当前归档写入器，不取得服务租约，也不通过插件输出重新发布。
 */
#pragma once
#include "desktop_run_log.hpp"
#include "diagnostics.hpp"
#include <stdexcept>

namespace plugin_runtime::workbench {
/** @brief 只传递桥接生成的白名单文本与真实操作号。由桥接隔离写入失败并标记缺口。 */
inline auto runtimeLogSink(std::weak_ptr<DesktopRunLogOwner> writer)
{
    return [writer = std::move(writer)](const host::DiagnosticRecord& record) {
        ui::OutputDiagnostic diagnostic{{}, "WORKBENCH_RUNTIME"};
        if (record.operation.valid()) diagnostic.operation = record.operation;
        const auto level = record.error ? ui::OutputLevel::Warning : ui::OutputLevel::Info;
        const auto archive = writer.lock();
        if (!archive || !archive->write(record.text, level, std::move(diagnostic)).hasValue())
            throw std::runtime_error("Runtime diagnostic was not archived");
    };
}
} // namespace plugin_runtime::workbench
