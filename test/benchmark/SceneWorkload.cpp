#include "SceneWorkload.h"

auto SceneWorkload::create(Grid grid) -> std::expected<SceneWorkload, fungl::Error>
{
    SceneWorkload world;
    world.edits_.reserve(Tiles * Tiles * Depth);
    constexpr auto largeColumns = 4UZ;
    static_assert(largeColumns * largeColumns == std::to_underlying(Grid::Large));
    const auto panels = static_cast<std::size_t>(grid);
    const auto columns = grid == Grid::Large ? largeColumns : panels;

    // Both offscreen runs start with the same two panels in the same painter order.
    for (const auto panel : std::views::iota(0UZ, panels))
    {
        const auto row = panel / columns;
        const fungl::Point origin{.x = static_cast<float>((panel % columns) * Pane), .y = static_cast<float>(row * Pane)};

        for (const auto tile : std::views::iota(0UZ, Tiles * Tiles))
        {
            auto chain = world.addTile(tile, origin, panel == 0 && panels > 1);

            if (!chain)
            {
                return std::unexpected{std::move(chain.error())};
            }

            if (panel == 0)
            {
                world.groups_[tile] = *chain;
            }
            else if (panel == 1 && tile == CenterTile)
            {
                world.hidden_ = chain->front();
            }
        }
    }

    return world;
}

auto SceneWorkload::addTile(std::size_t tile, fungl::Point origin, bool overlap) -> std::expected<Chain, fungl::Error>
{
    Chain chain;
    auto parent = scene_.root();

    for (auto& group : chain)
    {
        auto added = scene_.addGroup(parent);

        if (!added)
        {
            return std::unexpected{std::move(added.error())};
        }

        group = *added;
        parent = group;
    }

    // Each 8 x 8 tile occupies one page of 128 triangles.
    constexpr std::size_t cells = 8;
    constexpr auto pitch = Pane / (Tiles * cells);
    constexpr fungl::Size size{.width = pitch - 1, .height = pitch - 1};

    for (const auto cell : std::views::iota(0UZ, cells * cells))
    {
        const auto x = ((tile % Tiles) * cells) + (cell % cells);
        const auto y = ((tile / Tiles) * cells) + (cell / cells);
        const fungl::Point position{.x = static_cast<float>(x * pitch), .y = static_cast<float>(y * pitch)};
        const fungl::Color color{.r = origin.x == 0 ? 1.0F : 0.5F, .g = static_cast<float>(x % 2), .b = static_cast<float>(y % 2)};
        fungl::Rectangle box{.position = origin + position, .size = size, .color = color};

        // Move one cell from each neighbor behind and in front of the editable red cell.
        if (overlap && cell == (cells * cells) - 1 && (tile == CenterTile - 1 || tile == CenterTile + 1))
        {
            constexpr float middle = Pane * 0.5F;
            constexpr fungl::Size marker{.width = 8, .height = 8};
            constexpr fungl::Color overlay{.b = 1, .a = 0.5F};
            box = {.position = {.x = middle, .y = middle}, .size = marker, .color = tile < CenterTile ? fungl::Color{.g = 1} : overlay};
        }

        if (auto leaf = scene_.add(parent, box); !leaf)
        {
            return std::unexpected{std::move(leaf.error())};
        }
    }

    return chain;
}

auto SceneWorkload::returnToTile(std::size_t frame) -> std::expected<void, fungl::Error>
{
    // Look away, edit the home tile, return without an edit, then restore.
    const auto phase = frame % 4;
    pan_ = phase < 2 ? static_cast<float>(Pane) : 0.0F;

    if (phase % 2 == 0)
    {
        return {};
    }

    return scene_.setTransform(groups_[CenterTile].front(), {.tx = phase == 1 ? 1.0F : 0.0F});
}

auto SceneWorkload::edit(Motion motion, std::size_t frame) -> std::expected<void, fungl::Error>
{
    if (motion == Motion::Return)
    {
        return returnToTile(frame);
    }

    // The other motions alternate between a displaced pose and the initial pose.
    const float step = frame % 2 == 0 ? 1.0F : 0.0F;

    if (motion == Motion::Still || motion == Motion::Pan)
    {
        pan_ = motion == Motion::Pan ? step : 0;
        return {};
    }

    if (motion == Motion::Hidden)
    {
        return scene_.setTransform(hidden_, {.tx = step});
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
