#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <utility>

// One pending request, completed from another thread and awaited with a deadline.
// A result that arrives after a timeout is kept for the next wait.
template <class T>
class TimedSlot {
    std::mutex lock;
    std::condition_variable changed;
    T value{};
    bool ready = false;
public:
    void put(T v) {
        {
            std::lock_guard<std::mutex> guard(lock);
            value = std::move(v);
            ready = true;
        }
        changed.notify_all();
    }
    bool take(T& out, std::chrono::milliseconds limit) {
        std::unique_lock<std::mutex> guard(lock);
        if (!changed.wait_for(guard, limit, [this] { return ready; })) return false;
        out = std::move(value);
        value = T{};
        ready = false;
        return true;
    }
};
