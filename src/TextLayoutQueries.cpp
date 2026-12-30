module fungl;

import std;

namespace fungl
{
    namespace
    {
        // At a soft wrap the same source offset ends one line and starts the next.
        // Prefer the last line that has started, clamping points above the first.
        [[nodiscard]] auto LineIndex(std::span<const TextLine> lines, const auto& started) noexcept -> std::size_t
        {
            const auto next = std::ranges::partition_point(lines, started);
            return next == std::begin(lines) ? 0 : static_cast<std::size_t>(std::prev(next) - std::begin(lines));
        }
    }

    auto TextLayout::hitTest(Point point) const noexcept -> TextPosition
    {
        if (std::empty(lines_))
        {
            return {};
        }

        const auto row = LineIndex(lines_, [&](const TextLine& line) { return line.position.y <= point.y; });
        const auto& stops = stops_[row];
        const double x = static_cast<double>(point.x) - lines_[row].position.x;

        // Each midpoint belongs to the caret on its right, including coincident stops.
        const auto columns = std::views::iota(0UZ, lines_[row].length);
        const auto column = std::ranges::partition_point(
            columns, [&](std::size_t i) { return std::midpoint(static_cast<double>(stops[i]), static_cast<double>(stops[i + 1])) <= x; });
        return {.line = row, .column = static_cast<std::size_t>(column - std::begin(columns))};
    }

    auto TextLayout::caretPosition(TextPosition position) const noexcept -> Point
    {
        if (std::empty(lines_))
        {
            return {};
        }

        const auto row = std::min(position.line, std::size(lines_) - 1);
        const auto& line = lines_[row];
        const auto column = std::min(position.column, line.length);
        return {.x = line.position.x + static_cast<float>(stops_[row][column]), .y = line.position.y};
    }

    auto TextLayout::offsetAt(TextPosition position) const noexcept -> std::size_t
    {
        if (std::empty(lines_))
        {
            return 0;
        }

        const auto& line = lines_[std::min(position.line, std::size(lines_) - 1)];
        return line.start + std::min(position.column, line.length);
    }

    auto TextLayout::positionAt(std::size_t offset) const noexcept -> TextPosition
    {
        if (std::empty(lines_))
        {
            return {};
        }

        const auto row = LineIndex(lines_, [offset](const TextLine& line) { return line.start <= offset; });
        const auto& line = lines_[row];
        return {.line = row, .column = std::min(offset - line.start, line.length)};
    }

    auto TextLayout::selectionRects(std::size_t first, std::size_t last) const -> std::vector<Viewport>
    {
        if (std::empty(lines_) || first == last)
        {
            return {};
        }

        if (first > last)
        {
            std::swap(first, last);
        }

        const auto from = positionAt(first);
        const auto to = positionAt(last);
        std::vector<Viewport> result;
        result.reserve(to.line - from.line + 1);

        for (const auto row : std::views::iota(from.line, to.line + 1))
        {
            const auto& line = lines_[row];
            const auto& stops = stops_[row];
            const int left = stops[row == from.line ? from.column : 0];
            const int right = stops[row == to.line ? to.column : line.length];

            if (left < right)
            {
                result.push_back({.position = {.x = line.position.x + static_cast<float>(left), .y = line.position.y},
                                  .size = {.width = right - left, .height = line.size.height}});
            }
        }

        return result;
    }
}
