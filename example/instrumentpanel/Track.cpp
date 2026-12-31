#include "Track.h"

namespace panel
{
    namespace
    {
        constexpr std::array Tracks{Track{.callSign = "FL271", .start = {.x = 16, .y = -16}, .course = 214},
                                    Track{.callSign = "AX048", .start = {.x = -22, .y = -22}, .course = 123},
                                    Track{.callSign = "NT120", .start = {.x = -10, .y = -9}, .course = 197},
                                    Track{.callSign = "KC416", .start = {.x = -29, .y = 3}, .course = 302},
                                    Track{.callSign = "SA031", .start = {.x = -15, .y = 22}, .course = 66},
                                    Track{.callSign = "TN902", .start = {.x = 18, .y = 19}, .course = 346},
                                    Track{.callSign = "MX152", .start = {.x = 28, .y = 1}, .course = 170},
                                    Track{.callSign = "BA704", .start = {.x = 3, .y = -32}, .course = 226},
                                    Track{.callSign = "UX505", .start = {.x = 4, .y = 33}, .course = 292},
                                    Track{.callSign = "EK433", .start = {.x = -5, .y = 5}, .course = 237},
                                    Track{.callSign = "NV312", .start = {.x = 6, .y = -2}, .course = 89},
                                    Track{.callSign = "CP821", .start = {.x = -41, .y = -8}, .course = 73},
                                    Track{.callSign = "FS117", .start = {.x = 47, .y = -32}, .course = 306},
                                    Track{.callSign = "QF604", .start = {.x = -26, .y = 56}, .course = 214},
                                    Track{.callSign = "VS052", .start = {.x = 36, .y = 48}, .course = 105},
                                    Track{.callSign = "WA463", .start = {.x = -42, .y = -45}, .course = 249},
                                    Track{.callSign = "SB374", .start = {.x = 67, .y = 16}, .course = 162}};
        constexpr float TurnRate = 3;
    }

    auto Traffic() -> std::span<const Track>
    {
        return Tracks;
    }

    auto Track::direction(float seconds) const -> fungl::Point
    {
        return fungl::Transform2D::rotation(course + (TurnRate * seconds)).apply({.y = -1});
    }

    auto Track::position(float seconds) const -> fungl::Point
    {
        // Staggered holding patterns keep traffic returning across the rim.
        constexpr float radius = 5;
        const auto delta = direction(seconds) - direction(0);
        return start + fungl::Point{.x = delta.y, .y = -delta.x} * radius;
    }
}
