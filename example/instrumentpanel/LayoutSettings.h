#pragma once

#include "Placement.h"

namespace panel
{
    struct LayoutSettings
    {
        Placements placements{Tiled};
        Portal front{Portal::Flight};

        constexpr auto operator==(const LayoutSettings&) const noexcept -> bool = default;

        [[nodiscard]] auto serialize() const -> std::string;
        [[nodiscard]] static auto parse(std::string_view text) -> std::expected<LayoutSettings, fungl::Error>;
    };
}
