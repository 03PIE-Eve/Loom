/** @file business_reporter_failure.cpp
 * @brief Tests-only real Reporter start failure; reuse its original ABI, state table and monotonic IDs.
 */
#if defined(PLUGIN_RUNTIME_ABI_EXPORTS)
#error The delegated Reporter query must remain private to this translation unit.
#endif
#if !defined(PLUGIN_RUNTIME_EXAMPLE_REPORTER_FAIL_RECOVERY)
#error The failure policy must be explicit for each test artifact.
#endif

#define plugin_runtime_query_v1 originalReporterQuery
#include "../../examples/native_services/reporter.cpp"
#undef plugin_runtime_query_v1

namespace {
PluginRuntimeStatus PLUGIN_RUNTIME_CALL failureStart(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    const auto* value = example::find(id);
    if (!value || !request || value->started)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (id == 2 || (PLUGIN_RUNTIME_EXAMPLE_REPORTER_FAIL_RECOVERY && id > 2))
        return PLUGIN_RUNTIME_E_FAILED;
    return start(id, request);
}
} // namespace

extern "C" __declspec(dllexport) PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(std::uint32_t abi, const PluginRuntimeHostV1* input,
                                                                          PluginRuntimePluginApiV1* output)
{
    const auto status = originalReporterQuery(abi, input, output);
    if (status == PLUGIN_RUNTIME_OK)
        output->start = failureStart;
    return status;
}
