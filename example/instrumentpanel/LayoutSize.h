#pragma once

import fungl;

namespace panel
{
    // Width and height in the parent's coordinate system. Each axis uses
    // finite sizes ordered 0 <= minimum <= preferred <= maximum.
    struct LayoutSize
    {
        fungl::Point minimum;
        fungl::Point preferred;
        fungl::Point maximum;

        [[nodiscard]] static constexpr auto fixed(fungl::Point size) -> LayoutSize
        {
            return {.minimum = size, .preferred = size, .maximum = size};
        }
    };
}
