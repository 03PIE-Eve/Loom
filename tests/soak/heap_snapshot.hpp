/** @file heap_snapshot.hpp
 * @brief 等间隔对照专用。仅聚合默认进程堆活动块的大小，不解引用或记录地址。
 */
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <windows.h>

namespace loom_probe {

/** @brief 在静止点遍历默认堆。持锁期间仅更新栈上整数，解锁后才排序和构造 JSON。 */
inline QJsonObject heapSnapshot()
{
    const HANDLE heap = GetProcessHeap();
    DWORD large[4096]{};
    int count = 0;
    qint64 blocks = 0;
    qint64 bytes = 0;
    qint64 smallBlocks[6]{};
    qint64 smallBytes[6]{};
    qint64 omitted = 0;
    qint64 freeBytes = 0, committed = 0, uncommitted = 0, overhead = 0;
    qint64 n96 = 0;
    PROCESS_HEAP_ENTRY entry{};
    if (!heap || !HeapLock(heap)) return {{"status", "lock-failed"}};
    while (HeapWalk(heap, &entry)) {
        if (entry.wFlags & PROCESS_HEAP_REGION) {
            committed += entry.Region.dwCommittedSize;
            uncommitted += entry.Region.dwUnCommittedSize;
            continue;
        }
        if (!entry.wFlags) freeBytes += entry.cbData;
        if (!(entry.wFlags & PROCESS_HEAP_ENTRY_BUSY)) continue;
        overhead += entry.cbOverhead;
        n96 += entry.cbData == 96;
        ++blocks;
        const DWORD size = entry.cbData;
        bytes += size;
        if (size >= 65536u) {
            if (count < 4096) large[count++] = size;
            else ++omitted;
        } else {
            // 64、256、1,024、4,096、16,384、65,536 为各组不含的上界。
            int group = 0;
            while (size >= (64u << (2 * group))) ++group;
            ++smallBlocks[group];
            smallBytes[group] += size;
        }
    }
    const DWORD error = GetLastError();
    if (!HeapUnlock(heap)) return {{"status", "unlock-failed"}};
    if (error != ERROR_NO_MORE_ITEMS) return {{"status", "walk-failed"}, {"error", qint64(error)}};

    std::sort(large, large + count);
    QJsonArray sizes;
    for (int i = 0; i < count;) {
        int next = i + 1;
        while (next < count && large[next] == large[i]) ++next;
        sizes.append(QJsonArray{qint64(large[i]), next - i});
        i = next;
    }
    QJsonArray groups;
    for (int i = 0; i < 6; ++i) groups.append(QJsonArray{64 << (2 * i), smallBlocks[i], smallBytes[i]});
    return {{"status", omitted ? "truncated" : "ok"}, {"blocks", blocks}, {"bytes", bytes},
            {"free", freeBytes}, {"regionCommit", committed}, {"regionReserveOnly", uncommitted},
            {"overhead", overhead}, {"n96", n96}, {"small", groups}, {"large", sizes}, {"omitted", omitted}};
}

} // namespace loom_probe
