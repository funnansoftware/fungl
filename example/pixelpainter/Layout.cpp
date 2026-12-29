#include "Layout.h"

#include "Artwork.h"

namespace
{
    constexpr int CellSize = 4;
    constexpr int CanvasTop = 10;
    constexpr int SidebarLeft = 68;
    constexpr int Width = 109;
    constexpr int Height = 74;
    constexpr int Margin = 3;
}

Layout::Layout(fungl::Size size)
    : unit{std::max(1, std::min(size.width / (Width + (2 * Margin)), size.height / (Height + (2 * Margin))))},
      left{(size.width - (Width * unit)) / 2},
      top{(size.height - (Height * unit)) / 2}
{
    constexpr int canvasSize = CanvasSide * CellSize;
    constexpr int previewTop = 14;
    constexpr fungl::Size previewSize{.width = Width - SidebarLeft, .height = 24};
    constexpr int compactWidth = 7;
    const int actionWidth = unit < 3 ? compactWidth : 2 * compactWidth;
    const fungl::Size toggleSize{.width = actionWidth + 2, .height = 3};
    const fungl::Size previewSaveSize{.width = actionWidth, .height = 3};
    canvas = box(0, CanvasTop, {.width = canvasSize, .height = canvasSize});
    preview = box(SidebarLeft, previewTop, previewSize);
    previewToggle = box(Width - previewSaveSize.width - 1 - toggleSize.width, CanvasTop, toggleSize);
    savePreview = box(Width - previewSaveSize.width, CanvasTop, previewSaveSize);

    constexpr int buttonHeight = 6;
    constexpr int toolTop = Height - buttonHeight;
    constexpr fungl::Size toolSize{.width = 20, .height = buttonHeight};
    pencil = box(SidebarLeft, toolTop, toolSize);
    eraser = box(Width - toolSize.width, toolTop, toolSize);

    constexpr int gap = 2;
    constexpr fungl::Size saveSize{.width = 21, .height = buttonHeight};
    constexpr fungl::Size editSize{.width = 11, .height = buttonHeight};
    constexpr int saveLeft = Width - saveSize.width;
    constexpr int clearLeft = saveLeft - gap - editSize.width;
    save = box(saveLeft, 0, saveSize);
    clear = box(clearLeft, 0, editSize);
    undo = box(clearLeft - gap - editSize.width, 0, editSize);
}

auto Layout::position(int x, int y) const -> fungl::Point
{
    return {.x = static_cast<float>(left + (x * unit)), .y = static_cast<float>(top + (y * unit))};
}

auto Layout::box(int x, int y, fungl::Size size) const -> fungl::Rectangle
{
    return {.position = position(x, y), .size = {.width = size.width * unit, .height = size.height * unit}};
}

auto Layout::tile(int x, int y) const -> fungl::Rectangle
{
    return box(CellSize * x, CanvasTop + (CellSize * y), {.width = CellSize, .height = CellSize});
}

auto Layout::swatch(std::size_t index) const -> fungl::Rectangle
{
    constexpr int columns = 6;
    constexpr int paletteTop = 45;
    constexpr int stride = 7;
    constexpr int length = stride - 1;
    const int i = static_cast<int>(index);
    return box(SidebarLeft + (stride * (i % columns)), paletteTop + (stride * (i / columns)), {.width = length, .height = length});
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
