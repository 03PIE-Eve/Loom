/** @file plugin.h
 * @brief Windows x64 C11 业务 ABI。宿主与模块以自然布局的固定宽度函数表传递句柄、借用字节和请求终态。
 */
#ifndef PLUGIN_RUNTIME_ABI_PLUGIN_H
#define PLUGIN_RUNTIME_ABI_PLUGIN_H
#include <stdint.h>

#if defined(_WIN32)
#define PLUGIN_RUNTIME_CALL __cdecl
#if defined(PLUGIN_RUNTIME_ABI_EXPORTS)
#define PLUGIN_RUNTIME_EXPORT __declspec(dllexport)
#else
#define PLUGIN_RUNTIME_EXPORT
#endif
#else
#define PLUGIN_RUNTIME_CALL
#define PLUGIN_RUNTIME_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t PluginRuntimeHandle;
typedef uint64_t PluginRuntimeRequestId;
typedef int32_t PluginRuntimeStatus;
#define PLUGIN_RUNTIME_ABI_MAJOR UINT32_C(1)
#define PLUGIN_RUNTIME_ABI_MINOR UINT32_C(0)
#define PLUGIN_RUNTIME_OK INT32_C(0)
#define PLUGIN_RUNTIME_PENDING INT32_C(1)
#define PLUGIN_RUNTIME_E_INVALID_ARGUMENT (-INT32_C(1))
#define PLUGIN_RUNTIME_E_UNSUPPORTED (-INT32_C(2))
#define PLUGIN_RUNTIME_E_NOT_FOUND (-INT32_C(3))
#define PLUGIN_RUNTIME_E_CLOSED (-INT32_C(4))
#define PLUGIN_RUNTIME_E_WRONG_THREAD (-INT32_C(5))
#define PLUGIN_RUNTIME_E_CANCELLED (-INT32_C(6))
#define PLUGIN_RUNTIME_E_ABI_PROTOCOL (-INT32_C(7))
#define PLUGIN_RUNTIME_E_LIMIT (-INT32_C(8))
#define PLUGIN_RUNTIME_E_FAILED (-INT32_C(9))
#define PLUGIN_RUNTIME_E_BUSY (-INT32_C(10))

#define PLUGIN_RUNTIME_CAP_DISPATCH UINT64_C(1)
#define PLUGIN_RUNTIME_CAP_SERVICES UINT64_C(2)
#define PLUGIN_RUNTIME_CAP_EFFECTS UINT64_C(4)
#define PLUGIN_RUNTIME_CAP_ALL (PLUGIN_RUNTIME_CAP_DISPATCH | PLUGIN_RUNTIME_CAP_SERVICES | PLUGIN_RUNTIME_CAP_EFFECTS)
/* SERVICES requires EFFECTS: every registered provider belongs to an effect. */
#define PLUGIN_RUNTIME_MAX_ID_BYTES UINT64_C(128)
#define PLUGIN_RUNTIME_MAX_VERSION_BYTES UINT64_C(64)
#define PLUGIN_RUNTIME_MAX_LABEL_BYTES UINT64_C(256)
#define PLUGIN_RUNTIME_MAX_LOG_BYTES UINT64_C(65536)
#define PLUGIN_RUNTIME_MAX_JSON_BYTES UINT64_C(1048576)
#define PLUGIN_RUNTIME_MAX_PLUGINS UINT32_C(64)
#define PLUGIN_RUNTIME_LOG_TRACE UINT32_C(0)
#define PLUGIN_RUNTIME_LOG_DEBUG UINT32_C(1)
#define PLUGIN_RUNTIME_LOG_INFO UINT32_C(2)
#define PLUGIN_RUNTIME_LOG_WARNING UINT32_C(3)
#define PLUGIN_RUNTIME_LOG_ERROR UINT32_C(4)

/** @brief 宿主用 struct_size 提供可写容量，生产方报告自身表长，调用方按已协商版本访问已知前缀。 */
typedef struct PluginRuntimeTableHeaderV1 {
    uint32_t struct_size;
    uint32_t abi_major;
    uint32_t abi_minor;
    uint32_t reserved;
} PluginRuntimeTableHeaderV1;

/** @brief 由发送方持有、按 size 读取的借用字节。size 大于零时 data 必须有效，无需终止符。
 * 输入只在调用期间有效，接收方需保留时须在返回前复制。JSON 使用 UTF-8 编码。
 * 对于结果字段，零字节表示没有结果，JSON 的 null 须显式编码。V1 没有共享缓冲区所有权协议。
 */
typedef struct PluginRuntimeBytesV1 {
    const uint8_t* data;
    uint64_t size;
} PluginRuntimeBytesV1;

typedef struct PluginRuntimeServiceKeyV1 {
    PluginRuntimeBytesV1 name;
    uint32_t interface_major;
    uint32_t reserved;
    PluginRuntimeHandle realm;
} PluginRuntimeServiceKeyV1;

typedef struct PluginRuntimeServiceMetadataV1 {
    uint32_t struct_size;
    uint32_t minor;
    PluginRuntimeBytesV1 capabilities_json;
} PluginRuntimeServiceMetadataV1;

/** @brief 宿主持有不可变的函数表，并保持其有效直至所有模块实例、回调和在途请求均已结束。
 * 非零句柄的作用域受上下文、模块代次和实例 epoch 限制。complete 和 log 可在任意线程复制输入，
 * 调用期间不得内联修改注册表或执行回调。其余操作须在宿主所属线程调用。
 * 失败时输出句柄或请求标识为零。所有入口均禁止异常越过 ABI 边界。
 */
typedef struct PluginRuntimeHostV1 {
    PluginRuntimeTableHeaderV1 header;
    uint64_t capabilities;
    uint64_t reserved;
    /* Final status only (OK or a defined negative error), exactly once for a
     * host-issued PENDING operation. Cancellation does not waive completion.
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* complete)(PluginRuntimeHandle context, PluginRuntimeRequestId request, PluginRuntimeStatus status,
                                        PluginRuntimeBytesV1 result_json);
    /** @brief 可从任意线程提交至多 PLUGIN_RUNTIME_MAX_LOG_BYTES 字节的 UTF-8 文本。
     * PLUGIN_RUNTIME_OK 表示宿主已将记录复制到该实例的有界内存日志。宿主配置接收端且日志已获准发布时才异步投递。
     * 磁盘归档取决于接收端的配置和写入结果。
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* log)(PluginRuntimeHandle context, uint32_t level, PluginRuntimeBytesV1 text);
    /* Cancels a plugin-originated host operation; completion still arrives. */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* request_cancel)(PluginRuntimeHandle context, PluginRuntimeRequestId request);
    /* Accepted host operations return PENDING with an ID. Delivery never runs
     * inline; request_complete is eventually called, even after cancellation.
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* dispatch)(PluginRuntimeHandle context, PluginRuntimeHandle callback, PluginRuntimeBytesV1 payload_json,
                                        PluginRuntimeRequestId* request);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* service_register)(PluginRuntimeHandle context, PluginRuntimeHandle effect,
                                                const PluginRuntimeServiceKeyV1* key, const PluginRuntimeServiceMetadataV1* metadata,
                                                PluginRuntimeHandle service_token, PluginRuntimeHandle* binding);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* service_withdraw)(PluginRuntimeHandle context, PluginRuntimeHandle binding, PluginRuntimeRequestId* request);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* service_invoke)(PluginRuntimeHandle context, const PluginRuntimeServiceKeyV1* key,
                                              uint32_t minimum_minor, PluginRuntimeBytesV1 required_capabilities_json,
                                              PluginRuntimeBytesV1 method, PluginRuntimeBytesV1 payload_json,
                                              PluginRuntimeRequestId* request);
    /* Register before creating resources. ready reports setup exactly once.
     * Cleanup callback runs via plugin.request_cleanup, never via a raw pointer.
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* effect_create)(PluginRuntimeHandle context, PluginRuntimeBytesV1 label, PluginRuntimeHandle cleanup_callback,
                                             PluginRuntimeHandle* effect);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* effect_ready)(PluginRuntimeHandle context, PluginRuntimeHandle effect, PluginRuntimeStatus status,
                                            PluginRuntimeBytesV1 error_json);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* effect_request_cleanup)(PluginRuntimeHandle context, PluginRuntimeHandle effect,
                                                      PluginRuntimeRequestId* request);
} PluginRuntimeHostV1;

/** @brief 模块必须提供基础生命周期和请求回调。在已协商的可选能力组内，每个槽位都必须有效，其余能力组的槽位均为 NULL。
 * 查询返回的元数据字节须在模块映射期间保持有效且不可变。函数均在宿主所属线程执行，禁止抛出异常。
 * 每个异步入口接收宿主分配的请求标识。返回 PLUGIN_RUNTIME_PENDING 的请求必须恰好调用一次 host.complete，
 * 完成通知可能早于入口返回。其他返回值均是终态，此时禁止再调用 host.complete。
 * 宿主先复制提前到达的结果，等入口返回后再核对并结算。
 */
typedef struct PluginRuntimePluginApiV1 {
    PluginRuntimeTableHeaderV1 header;
    uint64_t capabilities;
    uint64_t required_host_capabilities;
    PluginRuntimeBytesV1 module_id;
    PluginRuntimeBytesV1 module_version;
    uint32_t plugin_count;
    uint32_t reserved;
    const PluginRuntimeBytesV1* plugins;
    /* Synchronous, no event-loop waits. Instance is nonzero only on OK.
     * One instance belongs to one activation context; config/plugin ID borrowed.
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* create)(PluginRuntimeHandle context, PluginRuntimeBytesV1 plugin_id, PluginRuntimeBytesV1 config_json,
                                      PluginRuntimeHandle* instance);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* start)(PluginRuntimeHandle instance, PluginRuntimeRequestId request);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* request_stop)(PluginRuntimeHandle instance, PluginRuntimeRequestId request);
    /* Synchronous, after stop, requests, callbacks and resources are drained.
     * Failure keeps the instance and module resident; never free on failure.
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* destroy)(PluginRuntimeHandle instance);
    /* Cancels host-initiated plugin work, without completing or destroying it. */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* cancel_request)(PluginRuntimeHandle instance, PluginRuntimeRequestId request);
    /* Final delivery for a plugin-originated host operation. Synchronous ACK;
     * no PENDING, no recursive complete, borrowed result copied if retained.
     */
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* request_complete)(PluginRuntimeHandle instance, PluginRuntimeRequestId request, PluginRuntimeStatus status,
                                                PluginRuntimeBytesV1 result_json);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* dispatch)(PluginRuntimeHandle instance, PluginRuntimeHandle callback, PluginRuntimeBytesV1 payload_json,
                                        PluginRuntimeRequestId request);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* invoke_service)(PluginRuntimeHandle instance, PluginRuntimeHandle service_token, PluginRuntimeBytesV1 method,
                                              PluginRuntimeBytesV1 payload_json, PluginRuntimeRequestId request);
    PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* request_cleanup)(PluginRuntimeHandle instance, PluginRuntimeHandle effect,
                                               PluginRuntimeHandle cleanup_callback, PluginRuntimeRequestId request);
} PluginRuntimePluginApiV1;

/** @brief 入口仅协商函数表，调用期间禁止回调宿主、创建资源或执行生命周期操作。
 * host_abi 指定主版本，次版本、结构长度和能力位由表提供。宿主在 output.header.struct_size 中写入容量，
 * 模块至多写入该容量和自身表长的较小值，并报告自身表长。协商成功后模块才可保留 host。
 * 主版本相同、已知前缀完整且能力可识别时允许较新的次版本或尾部扩展。
 * 出现未知能力位或宿主缺少模块必需的能力时，必须拒绝协商。
 */
typedef PluginRuntimeStatus(PLUGIN_RUNTIME_CALL* PluginRuntimeQueryFnV1)(uint32_t host_abi, const PluginRuntimeHostV1* host,
                                                   PluginRuntimePluginApiV1* output);
/** @brief 按 PluginRuntimeQueryFnV1 协商模块与宿主的业务函数表。宿主校验成功后才进入实例生命周期。 */
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(uint32_t host_abi, const PluginRuntimeHostV1* host,
                                                       PluginRuntimePluginApiV1* output);

#ifdef __cplusplus
}
#endif
#endif
