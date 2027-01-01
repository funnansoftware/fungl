#include "Layout.h"

#include "Artwork.h"

namespace
{
    constexpr int CellSize = 4;
}

auto Layout::tile(int x, int y) const -> fungl::Rectangle
{
    const int side = CellSize * unit;
    return {.position = {.x = canvas.position.x + static_cast<float>(side * x), .y = canvas.position.y + static_cast<float>(side * y)},
            .size = {.width = side, .height = side}};
}

auto Layout::cell(fungl::Point point) const -> std::optional<int>
{
    const auto bounds = canvas.bounds();

    if (!bounds.contains(point))
    {
        return std::nullopt;
    }

    // Tile edges are integral. Subtracting a negative origin first could round a hit up to the next tile.
    const auto cellIndex = [this](float coordinate, float origin)
    {
        const auto whole = static_cast<int>(std::floor(coordinate));
        // A very large canvas can round its far edge outward when converted to float.
        return std::min((whole - static_cast<int>(origin)) / (CellSize * unit), CanvasSide - 1);
    };
    return (cellIndex(point.y, bounds.top) * CanvasSide) + cellIndex(point.x, bounds.left);
}
