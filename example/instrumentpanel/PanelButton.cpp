#include "PanelButton.h"

#include "Drawing.h"

namespace panel
{
    namespace
    {
        [[nodiscard]] auto Fill(fungl::Color accent, bool active, fungl::EnumFlags<fungl::ui::ControlState> state) -> fungl::Color
        {
            if (state.test(fungl::ui::ControlState::Pressed))
            {
                return Muted;
            }

            if (state.test(fungl::ui::ControlState::Hovered))
            {
                return active ? White : Rule;
            }

            constexpr fungl::Color background{.r = 0.09F, .g = 0.175F, .b = 0.235F};
            return active ? accent : background;
        }

        auto Face(fungl::DrawList& list, fungl::Size size, fungl::Color fill, bool focused) -> void
        {
            constexpr float radius = 4;

            if (!focused)
            {
                list.draw(fungl::Rectangle{.size = size, .color = fill, .radius = radius});
                return;
            }

            // Keep both bands inside the hit area. The dark band separates
            // the white focus ring even from a bright, selected button.
            constexpr int inset = 4;
            list.draw(fungl::Rectangle{.size = size, .color = Night, .outline = {.color = White, .thickness = 2}, .radius = radius});
            list.draw(fungl::Rectangle{.position = {.x = inset, .y = inset},
                                       .size = {.width = size.width - (2 * inset), .height = size.height - (2 * inset)},
                                       .color = fill,
                                       .radius = 1});
        }
    }

    auto PanelButton::operator()(fungl::DrawList& list, const fungl::ui::PaintContext& context) const -> void
    {
        using State = fungl::ui::ControlState;
        const bool checked = context.state.test(State::Checked);
        const bool active = alwaysHighlighted || checked;
        const auto color = checked ? selected : normal;
        const fungl::Point extent{.x = static_cast<float>(context.size.width), .y = static_cast<float>(context.size.height)};
        Face(list, context.size, Fill(color, active, context.state), context.state.test(State::Focused));
        Label(list, extent / 2, context.text, active || context.state.test(State::Pressed) ? Night : color);
    }
}
