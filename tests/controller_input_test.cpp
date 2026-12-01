#include "../app/src/main/cpp/controller_input.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <limits>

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
    return 0;
}
