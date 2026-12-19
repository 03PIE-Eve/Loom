#pragma once
// 限 Qt 5.15.2 的独立测试进程。用构造和销毁通知配对，不解引用被观察的 QObject。
#include <QtCore/QObject>
#include <array>
#include <map>
#include <mutex>
#include <stdexcept>
#include <windows.h>
#include <psapi.h>
QT_BEGIN_NAMESPACE
extern quintptr Q_CORE_EXPORT qtHookData[];
QT_END_NAMESPACE
namespace object_trace {
using Frames = std::array<unsigned,4>;
inline std::map<QObject*, Frames> alive;
inline std::mutex gate;
inline int observed = 0;
inline int released = 0;
inline DWORD gui;
inline quintptr base;
inline DWORD size;
inline void added(QObject* object)
{
    if (GetCurrentThreadId() != gui) return;
    void* stack[40];
    auto depth = CaptureStackBackTrace(1, 40, stack, nullptr);
    Frames trace{};
    size_t n = 0;
    for (int i=0; i<depth && n<trace.size(); ++i) {
        auto offset = reinterpret_cast<quintptr>(stack[i]) - base;
        if (offset < size) trace[n++] = static_cast<unsigned>(offset);
    }
    if (n) {
        std::lock_guard<std::mutex> guard(gate);
        if (!alive.emplace(object, trace).second) std::abort();
        ++observed;
    }
}
inline void removed(QObject* object)
{
    std::lock_guard<std::mutex> guard(gate);
    released += int(alive.erase(object));
}
inline void begin()
{
    auto mod = GetModuleHandleW(L"plugin_runtime_desktop.dll");
    MODULEINFO info{};
    if (!mod || !GetModuleInformation(GetCurrentProcess(),mod,&info,sizeof(info))
        || qtHookData[1]<7 || qtHookData[2]!=QT_VERSION || QT_VERSION!=0x050f02
        || qtHookData[3] || qtHookData[4]) throw std::runtime_error("Qt or module mismatch");
    base = reinterpret_cast<quintptr>(mod);
    size = info.SizeOfImage;
    gui = GetCurrentThreadId();
    qtHookData[3]=reinterpret_cast<quintptr>(&added);
    qtHookData[4]=reinterpret_cast<quintptr>(&removed);
}
inline void end() { qtHookData[3]=qtHookData[4]=0; }
inline QJsonArray snapshot()
{
    std::map<Frames,int> counts;
    {
        std::lock_guard<std::mutex> guard(gate);
        for (const auto& item : alive) ++counts[item.second];
    }
    QJsonArray entries;
    for (const auto& item:counts) {
        QJsonArray entry{item.second};
        for(auto frame:item.first) if(frame) entry.append(int(frame));
        entries.append(entry);
    }
    return entries;
}
}
