#pragma once

#include "../aa/Instrument.h"

import fungl.vector;

namespace paths
{
    enum class Method : std::uint8_t
    {
        Analytic,
        Mesh,
        Stroke,
        Fill
    };

    // Each contact is a ring and a detached, flat-ended heading line.
    using Contact = std::array<aa::Stroke, 2>;

    struct AnalyticContact
    {
        Contact contact;

        auto draw(fungl::DrawList& list) const -> void;
    };

    using Glyph = std::variant<AnalyticContact, aa::Instrument, fungl::vector::Stroke, fungl::vector::Fill>;

    // The fringe mesh borrows the contact until draw-list capture.
    [[nodiscard]] auto Prepare(Method method, const Contact& contact) -> std::expected<Glyph, fungl::Error>;
}
