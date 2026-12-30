#include "SceneWorkload.h"

auto SceneWorkload::create() -> std::expected<SceneWorkload, fungl::Error>
{
    SceneWorkload world;
    world.edits_.reserve(Tiles * Tiles * Depth);
    constexpr std::size_t cells = 8;
    constexpr auto pitch = Pane / (Tiles * cells);
    constexpr fungl::Size size{.width = pitch - 1, .height = pitch - 1};

    // Insert complete tiles in order. Each 8 x 8 tile occupies one page of 128 triangles.
    for (auto&& [tile, chain] : std::views::zip(std::views::iota(0UZ), world.groups_))
    {
        auto parent = world.scene_.root();

        for (auto& group : chain)
        {
            auto added = world.scene_.addGroup(parent);

            if (!added)
            {
                return std::unexpected{std::move(added.error())};
            }

            group = *added;
            parent = group;
        }

        for (const auto cell : std::views::iota(0UZ, cells * cells))
        {
            const auto x = ((tile % Tiles) * cells) + (cell % cells);
            const auto y = ((tile / Tiles) * cells) + (cell / cells);
            const fungl::Point position{.x = static_cast<float>(x * pitch), .y = static_cast<float>(y * pitch)};
            const fungl::Color color{.r = 1, .g = static_cast<float>(x % 2), .b = static_cast<float>(y % 2)};

            if (auto leaf = world.scene_.add(parent, fungl::Rectangle{.position = position, .size = size, .color = color}); !leaf)
            {
                return std::unexpected{std::move(leaf.error())};
            }
        }
    }

    return world;
}

auto SceneWorkload::edit(Motion motion, std::size_t frame) -> std::expected<void, fungl::Error>
{
    // Each pair of frames moves away from the initial pose and back again.
    const float step = frame % 2 == 0 ? 1.0F : 0.0F;

    if (motion == Motion::Still || motion == Motion::Pan)
    {
        pan_ = motion == Motion::Pan ? step : 0;
        return {};
    }

    if (motion == Motion::Center || motion == Motion::Corner)
    {
        const auto& tile = motion == Motion::Center ? groups_[CenterTile] : groups_.front();
        return scene_.setTransform(tile.front(), {.tx = step});
    }

    // Include preparation in the timing. Submit the same local transforms in the same order as Nested.
    if (motion == Motion::Batched)
    {
        edits_.clear();

        for (const auto group : groups_ | std::views::join)
        {
            edits_.push_back({.id = group, .local = {.tx = step}});
        }

        return scene_.setTransforms(edits_);
    }

    // All three dense motions produce the same picture. Nested visits each tile's leaves four times.
    const auto levels = motion == Motion::Nested ? Depth : 1UZ;
    const float distance = motion == Motion::Nested ? step : step * Depth;

    for (const auto& tile : groups_)
    {
        for (const auto group : std::span{tile}.first(levels))
        {
            if (auto moved = scene_.setTransform(group, {.tx = distance}); !moved)
            {
                return moved;
            }
        }
    }

    return {};
}

auto SceneWorkload::edit(Sweep sweep, std::size_t frame) -> std::expected<void, fungl::Error>
{
    if (sweep.tiles == 0 || sweep.tiles > std::size(groups_) || sweep.levels == 0 || sweep.levels > Depth)
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Scene sweep exceeds the tile or group range"}};
    }

    // A stride coprime to the tile count scatters each prefix without revisiting a tile.
    constexpr auto stride = 157UZ;
    static_assert(std::gcd(stride, Tiles * Tiles) == 1);
    const float distance = frame % 2 == 0 ? static_cast<float>(Depth) / static_cast<float>(sweep.levels) : 0.0F;

    if (sweep.batched)
    {
        edits_.clear();
    }

    for (const auto i : std::views::iota(0UZ, sweep.tiles))
    {
        const auto& tile = groups_[(CenterTile + (i * stride)) % std::size(groups_)];

        for (const auto group : std::span{tile}.first(sweep.levels))
        {
            if (sweep.batched)
            {
                edits_.push_back({.id = group, .local = {.tx = distance}});
            }
            else if (auto moved = scene_.setTransform(group, {.tx = distance}); !moved)
            {
                return moved;
            }
        }
    }

    if (sweep.batched)
    {
        return scene_.setTransforms(edits_);
    }

    return {};
}

auto SceneWorkload::draw(fungl::RenderTarget& target, std::size_t views) const -> void
{
    constexpr fungl::Viewport left{.size = {.width = Pane, .height = Pane}};
    constexpr fungl::Viewport right{.position = {.x = Pane}, .size = left.size};
    constexpr float midpoint = Pane * 0.5F;
    const fungl::Point center{.x = midpoint + pan_, .y = midpoint};
    target.clear();
    target.draw(scene_, {.viewport = left, .camera = fungl::Camera{.position = center}});

    if (views == 2)
    {
        target.draw(scene_, {.viewport = right, .camera = fungl::Camera{.position = center, .zoom = 2}});
    }
}
