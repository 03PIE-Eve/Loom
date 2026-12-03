#pragma once

#include <plugin_runtime/task.hpp>
#include <algorithm>

namespace plugin_runtime::detail {
/** @brief 所有者在同一线程登记和撤回一组任务观察。被观察的任务可在其他线程完成。 */
class TaskSubscriptions {
public:
    TaskSubscriptions() = default;
    TaskSubscriptions(const TaskSubscriptions&) = delete;
    TaskSubscriptions& operator=(const TaskSubscriptions&) = delete;
    ~TaskSubscriptions() { clear(); }

    template<class T, class F> void observe(const Task<T>& task, F callback)
    {
        std::weak_ptr<TaskState<T>> source = task.state_;
        disconnect_.emplace_back([source, this] {
            if (auto state = source.lock()) {
                // finish 可能已把观察者移出。闭包析构也可能重入 Task，必须在锁外释放。
                typename TaskState<T>::Observer removed;
                std::lock_guard<std::mutex> lock(state->mutex);
                auto& observers = state->observers;
                auto it = std::find_if(observers.begin(), observers.end(), [this](const auto& observer) {
                    const auto* entry = observer.template target<Entry<T>>();
                    return entry && entry->group == this;
                });
                if (it != observers.end()) {
                    removed = std::move(*it);
                    observers.erase(it);
                }
            }
        });
        task.state_->observe(Entry<T>{this, std::move(callback)});
    }

    void clear()
    {
        auto pending = std::exchange(disconnect_, {});
        for (auto& disconnect : pending) disconnect();
    }

private:
    template<class T> struct Entry {
        const TaskSubscriptions* group;
        typename TaskState<T>::Observer callback;
        void operator()(typename Task<T>::Snapshot result) const { callback(std::move(result)); }
    };
    std::vector<std::function<void()>> disconnect_;
};
} // namespace plugin_runtime::detail
