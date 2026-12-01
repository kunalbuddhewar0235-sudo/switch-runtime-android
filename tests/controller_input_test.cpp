#include "../app/src/main/cpp/controller_input.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <limits>
#include <thread>
#include <vector>
#include <atomic>

int main() {
    using namespace switchruntime;
    using namespace std::chrono_literals;

    ControllerInputConsumer consumer(16);
    const auto first = consumer.submit(0x15, 1.5f, -1.5f, 0.25f, -0.5f, 100);
    assert(consumer.wait_until_consumed(first, 2s));

    const auto state = consumer.snapshot();
    assert(state.sequence == first);
    assert(state.buttons == 0x15);
    assert(state.left_x == 1.0f);
    assert(state.left_y == -1.0f);
    assert(state.right_x == 0.25f);
    assert(state.right_y == -0.5f);
    assert(state.timestamp_nanos == 100);

    const auto second = consumer.submit(0x800, std::numeric_limits<float>::quiet_NaN(),
                                        std::numeric_limits<float>::infinity(), 0.0f, 0.0f, 200);
    assert(consumer.wait_until_consumed(second, 2s));
    const auto next = consumer.snapshot();
    assert(next.sequence == second);
    assert(next.buttons == 0x800);
    assert(next.left_x == 0.0f);
    assert(next.left_y == 0.0f);

    const auto release = consumer.submit(0, 0, 0, 0, 0, 300);
    assert(consumer.wait_until_consumed(release, 2s));
    const auto neutral = consumer.snapshot();
    assert(neutral.sequence == release);
    assert(neutral.buttons == 0);
    assert(neutral.left_x == 0 && neutral.left_y == 0);
    assert(neutral.right_x == 0 && neutral.right_y == 0);
    // Deterministic overflow: pause the consumer, overfill the bounded queue,
    // then resume and verify newest-state delivery and exact drop accounting.
    ControllerInputConsumer overflow(8, true);
    for (std::uint64_t i = 1; i <= 20; ++i)
        assert(overflow.submit(i, 0, 0, 0, 0, i) == i);
    assert(overflow.pending_events() == 8);
    assert(overflow.dropped_events() == 12);
    overflow.resume_consumer();
    assert(overflow.wait_until_consumed(20, 2s));
    assert(overflow.snapshot().sequence == 20);
    assert(overflow.snapshot().buttons == 20);
    assert(overflow.pending_events() == 0);

    // Bounded queue accounting and high-volume producer/consumer stress.
    ControllerInputConsumer stress(8);
    constexpr std::uint64_t kEvents = 100000;
    std::atomic<std::uint64_t> highest{0};
    std::vector<std::thread> producers;
    for (int producer = 0; producer < 4; ++producer) {
        producers.emplace_back([&, producer] {
            for (std::uint64_t i = 0; i < kEvents / 4; ++i) {
                const auto seq = stress.submit(
                    static_cast<std::uint64_t>(producer + 1),
                    static_cast<float>(i % 3) - 1.0f, 0.0f, 0.0f, 0.0f,
                    i + 1);
                auto observed = highest.load(std::memory_order_relaxed);
                while (observed < seq &&
                       !highest.compare_exchange_weak(observed, seq,
                           std::memory_order_relaxed)) {}
            }
        });
    }
    for (auto& producer : producers) producer.join();
    const auto final_sequence = highest.load(std::memory_order_relaxed);
    assert(final_sequence == kEvents);
    assert(stress.wait_until_consumed(final_sequence, 5s));
    const auto final_state = stress.snapshot();
    assert(final_state.sequence == final_sequence);
    assert(final_state.left_x >= -1.0f && final_state.left_x <= 1.0f);
    assert(stress.dropped_events() <= kEvents);
    assert(stress.pending_events() == 0);
    assert(stress.capacity() == 8);

    // Queue overflow is race-dependent because the worker is intentionally
    // concurrent; assert accounting invariants rather than assuming a drop.
    assert(stress.snapshot().sequence <= stress.submitted_sequence());
    return 0;
}
