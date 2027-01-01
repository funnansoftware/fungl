#pragma once

import std;
import fungl;
import fungl.ui;

namespace panel
{
    // Custom painter for the panel's bitmap captions and inset focus ring.
    struct PanelButton
    {
        fungl::Color normal;
        fungl::Color selected{};
        bool alwaysHighlighted{};

        auto operator()(fungl::DrawList& list, const fungl::ui::PaintContext& context) const -> void;
    };
}
