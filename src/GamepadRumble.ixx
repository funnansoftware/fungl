export module fungl:gamepad_rumble;

import std;

export namespace fungl
{
    // Motor strengths in [0, 1] and a duration in [0, 65535] milliseconds.
    // A zero duration or two zero strengths stop the current effect.
    struct GamepadRumble
    {
        float lowFrequency{};
        float highFrequency{};
        std::chrono::milliseconds duration{};
    };
}
