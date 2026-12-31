#pragma once

import std;
import fungl;

namespace panel
{
    struct Flight
    {
        float pitch{};
        float bank{};
        float heading{};
        float speed{};
        float altitude{};
    };

    auto DrawFlight(fungl::RenderTarget& target, const Flight& flight) -> void;
}
