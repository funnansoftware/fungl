#include "PanelButton.h"

#include "Drawing.h"

namespace panel
{
    namespace
    {
        [[nodiscard]] auto Fill(fungl::Color accent, bool active, PanelButton::State state) -> fungl::Color
        {
            if (state.pressed)
            {
                return Muted;
            }

            if (state.hovered)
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

    auto PanelButton::arrange(fungl::scene::Scene& scene, fungl::scene::NodeId parent, fungl::Bounds bounds, std::string_view text,
                              fungl::Color color, bool active) -> std::expected<void, fungl::Error>
    {
        return arrange(scene, parent, bounds, text, color, active, {});
    }

    auto PanelButton::arrange(fungl::scene::Scene& scene, fungl::scene::NodeId parent, fungl::Bounds bounds, std::string_view text,
                              fungl::Color color, bool active, State state) -> std::expected<void, fungl::Error>
    {
        const fungl::Point position{.x = bounds.left, .y = bounds.top};
        const fungl::Point extent{.x = bounds.right - bounds.left, .y = bounds.bottom - bounds.top};
        const fungl::Size size{.width = static_cast<int>(extent.x), .height = static_cast<int>(extent.y)};
        const bool attached = scene.contains(node_);

        if (!attached || size_ != size || text_ != text || color_ != color || active_ != active || state_ != state)
        {
            const auto button = Artwork{[&](fungl::DrawList& list)
                                        {
                                            Face(list, size, Fill(color, active, state), state.focused);
                                            Label(list, extent / 2, text, active || state.pressed ? Night : color);
                                        }};

            if (!attached)
            {
                auto leaf = scene.add(parent, button);

                if (!leaf)
                {
                    return std::unexpected{std::move(leaf.error())};
                }

                node_ = *leaf;
            }
            else if (auto result = scene.update(node_, button); !result)
            {
                return result;
            }

            size_ = size;
            text_ = text;
            color_ = color;
            active_ = active;
            state_ = state;
        }

        if (!attached || position_ != position)
        {
            if (auto result = scene.setTransform(node_, fungl::Transform2D::translation(position)); !result)
            {
                return result;
            }

            position_ = position;
        }

        return {};
    }

    auto PanelButton::node() const -> fungl::scene::NodeId
    {
        return node_;
    }
}
