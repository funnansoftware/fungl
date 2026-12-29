export module fungl:touch_state;

import std;
import :point;

export namespace fungl
{
    // An active contact or a snapshot taken when a finger pressed, released or canceled.
    struct TouchState
    {
        std::uint64_t device{};
        std::uint64_t finger{};
        Point position{};
        Point delta{}; // Accumulated motion in window units since the last poll or wait.
        float pressure{};
        bool synthetic{};
    };
}
