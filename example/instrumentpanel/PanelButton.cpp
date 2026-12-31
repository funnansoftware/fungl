#include "PanelButton.h"

#include "Drawing.h"

namespace panel
{
    auto PanelButton::arrange(fungl::scene::Scene& scene, fungl::scene::NodeId parent, fungl::Bounds bounds, std::string_view text,
                              fungl::Color color, bool active) -> std::expected<void, fungl::Error>
    {
        const fungl::Point position{.x = bounds.left, .y = bounds.top};
        const fungl::Point extent{.x = bounds.right - bounds.left, .y = bounds.bottom - bounds.top};
        const fungl::Size size{.width = static_cast<int>(extent.x), .height = static_cast<int>(extent.y)};
        const bool attached = scene.contains(node_);

        if (!attached || size_ != size || text_ != text || color_ != color || active_ != active)
        {
            const auto button = Artwork{[&](fungl::DrawList& list)
                                        {
                                            constexpr fungl::Color background{.r = 0.09F, .g = 0.175F, .b = 0.235F};
                                            list.draw(fungl::Rectangle{.size = size, .color = active ? color : background, .radius = 4});
                                            Label(list, extent / 2, text, active ? Night : color);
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
