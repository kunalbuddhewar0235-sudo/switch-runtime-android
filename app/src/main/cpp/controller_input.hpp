#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>

namespace switchruntime {

struct ControllerState final {
    std::uint64_t sequence = 0;
    std::uint64_t buttons = 0;
    float left_x = 0.0f;
    float left_y = 0.0f;
    float right_x = 0.0f;
    float right_y = 0.0f;
    std::uint64_t timestamp_nanos = 0;
};

// Native ingress/consumer boundary. The worker drains bounded events and
// publishes each complete state under one lock, so readers never see mixed
// generations of buttons and axes. This is host-side input consumption only;
// Horizon services are deliberately not called here.
class ControllerInputConsumer final {
public:
    explicit ControllerInputConsumer(std::size_t capacity = 256, bool start_paused = false)
        : capacity_(std::max<std::size_t>(capacity, 8)), paused_(start_paused) {
        worker_ = std::thread([this] { consume(); });
    }

    ~ControllerInputConsumer() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        condition_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    ControllerInputConsumer(const ControllerInputConsumer&) = delete;
    ControllerInputConsumer& operator=(const ControllerInputConsumer&) = delete;

    std::uint64_t submit(std::uint64_t buttons, float left_x, float left_y,
                         float right_x, float right_y,
                         std::uint64_t timestamp_nanos) {
        ControllerState state{};
        state.buttons = buttons;
        state.left_x = normalize(left_x);
        state.left_y = normalize(left_y);
        state.right_x = normalize(right_x);
        state.right_y = normalize(right_y);
        state.timestamp_nanos = timestamp_nanos;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            state.sequence = ++submitted_sequence_;
            if (queue_.size() >= capacity_) {
                queue_.pop_front();
                ++dropped_events_;
            }
            queue_.push_back(state);
        }
        condition_.notify_one();
        return state.sequence;
    }

    ControllerState snapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return latest_;
    }

    std::uint64_t dropped_events() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return dropped_events_;
    }

    std::size_t pending_events() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

    std::size_t capacity() const noexcept { return capacity_; }

    // Primarily useful for deterministic queue-pressure tests and controlled
    // runtime startup. Production consumers are unpaused by default.
    void resume_consumer() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            paused_ = false;
        }
        condition_.notify_all();
    }

    std::uint64_t submitted_sequence() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return submitted_sequence_;
    }

    bool wait_until_consumed(std::uint64_t sequence,
                             std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        return consumed_.wait_for(lock, timeout, [&] {
            return latest_.sequence >= sequence || stopping_;
        }) && latest_.sequence >= sequence;
    }

private:
    static float normalize(float value) noexcept {
        if (!std::isfinite(value)) return 0.0f;
        return std::clamp(value, -1.0f, 1.0f);
    }

    void consume() {
        for (;;) {
            ControllerState next{};
            {
                std::unique_lock<std::mutex> lock(mutex_);
                condition_.wait(lock, [&] { return stopping_ || (!paused_ && !queue_.empty()); });
                if (stopping_ && queue_.empty()) return;
                next = queue_.front();
                queue_.pop_front();
                latest_ = next;
            }
            consumed_.notify_all();
        }
    }

    const std::size_t capacity_;
    mutable std::mutex mutex_;
    std::condition_variable condition_;
    std::condition_variable consumed_;
    std::deque<ControllerState> queue_;
    std::thread worker_;
    std::uint64_t submitted_sequence_ = 0;
    std::uint64_t dropped_events_ = 0;
    ControllerState latest_{};
    bool stopping_ = false;
    bool paused_ = false;
};

} // namespace switchruntime
