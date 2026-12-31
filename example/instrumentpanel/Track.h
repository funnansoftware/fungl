#pragma once

import std;
import fungl;

namespace panel
{
    struct Track
    {
        std::string_view callSign;
        // East and south of the ownship in nautical miles.
        fungl::Point start;
        float course;

        [[nodiscard]] auto position(float seconds) const -> fungl::Point;
        [[nodiscard]] auto direction(float seconds) const -> fungl::Point;
    };

    [[nodiscard]] auto Traffic() -> std::span<const Track>;
}
