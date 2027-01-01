export module fungl.ui:paint_context;

import std;
import :align;

import fungl;
import :target;
import :control_state;
import :paint_kind;
import :resolved_style;
import :resolved_palette;

extern "C++" namespace fungl::ui
{
    struct Caption;
}

export extern "C++" namespace fungl::ui
{
    struct PaintContext
    {
        Target target;
        PaintKind kind;
        std::string_view text;
        std::optional<Color> swatch;
        EnumFlags<ControlState> state;
        Size size;
        float rasterScale{1};
        ResolvedStyle style;
        ResolvedPalette palette;

        [[nodiscard]] auto captionColor() const -> Color;
        auto drawCaption(DrawList& list, Bounds box, Align align) const -> void;
        auto drawDefault(DrawList& list) const -> void;

        // Borrowed by drawCaption for the duration of this paint.
        Caption* caption{};
    };

    using ControlPainter = std::function<void(DrawList&, const PaintContext&)>;
}
