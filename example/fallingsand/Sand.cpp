#include "Sand.h"

namespace
{
    constexpr fungl::Pixel Empty{.a = 0};

    // Each grain keeps its shade as it moves. Successive pours leave visible layers.
    constexpr std::array Palette{
        fungl::Pixel{.r = 255, .g = 207, .b = 102}, fungl::Pixel{.r = 255, .g = 175, .b = 75}, fungl::Pixel{.r = 247, .g = 133, .b = 70},
        fungl::Pixel{.r = 229, .g = 96, .b = 78},   fungl::Pixel{.r = 255, .g = 154, .b = 93}, fungl::Pixel{.r = 255, .g = 227, .b = 151},
    };

    [[nodiscard]] auto Row(fungl::Image& image, int y) -> std::span<fungl::Pixel>
    {
        const auto width = static_cast<std::size_t>(image.size().width);
        return image.pixels().subspan(static_cast<std::size_t>(y) * width, width);
    }

    [[nodiscard]] auto Cell(std::span<fungl::Pixel> row, std::size_t x) -> fungl::Pixel&
    {
        return row.subspan(x, 1).front();
    }

    [[nodiscard]] auto Destination(std::span<fungl::Pixel> below, std::size_t x, std::mt19937& random) -> std::optional<std::size_t>
    {
        if (Cell(below, x).a == 0)
        {
            return x;
        }

        const bool left = x > 0 && Cell(below, x - 1).a == 0;
        const bool right = x + 1 < std::size(below) && Cell(below, x + 1).a == 0;

        if (left && (!right || (random() & 1U) == 0))
        {
            return x - 1;
        }

        if (right)
        {
            return x + 1;
        }

        return std::nullopt;
    }
}

Sand::Sand(fungl::Image image) : image_{std::move(image)}, random_{std::random_device{}()}
{
}

auto Sand::image() const -> const fungl::Image&
{
    return image_;
}

auto Sand::takeChanges() -> bool
{
    return std::exchange(changed_, false);
}

auto Sand::pour(int x, int y) -> void
{
    constexpr int radius = 5;
    constexpr int attempts = 5;
    constexpr int variation = 28;
    constexpr std::size_t layerSize = 400;
    std::uniform_int_distribution<int> offset{-radius, radius};
    std::uniform_int_distribution<int> shade{0, variation};
    const auto [width, height] = image_.size();

    if (x < 0 || y < 0 || x >= width || y >= height)
    {
        return;
    }

    for (int i = 0; i < attempts; ++i)
    {
        const int column = std::clamp(x + offset(random_), 0, width - 1);
        const int row = i == 0 ? y : y + (offset(random_) / 2);

        if (row < 0 || row >= height)
        {
            continue;
        }

        auto& cell = Cell(Row(image_, row), static_cast<std::size_t>(column));

        if (cell.a == 0)
        {
            const auto color = Palette.at((grains_ / layerSize) % std::size(Palette));
            const int dim = shade(random_);
            cell = {.r = static_cast<std::uint8_t>(color.r - dim),
                    .g = static_cast<std::uint8_t>(color.g - dim),
                    .b = static_cast<std::uint8_t>(color.b - dim)};
            ++grains_;
            moving_ = true;
            changed_ = true;
        }
    }
}

auto Sand::erase(int x, int y) -> void
{
    const auto [width, height] = image_.size();

    if (x < 0 || y < 0 || x >= width || y >= height)
    {
        return;
    }

    for (int row = std::max(0, y - EraseRadius); row <= std::min(height - 1, y + EraseRadius); ++row)
    {
        auto cells = Row(image_, row);

        for (int column = std::max(0, x - EraseRadius); column <= std::min(width - 1, x + EraseRadius); ++column)
        {
            const int dx = column - x;
            const int dy = row - y;
            auto& cell = Cell(cells, static_cast<std::size_t>(column));

            if ((dx * dx) + (dy * dy) <= EraseRadius * EraseRadius && cell.a != 0)
            {
                cell = Empty;
                moving_ = true;
                changed_ = true;
            }
        }
    }
}

auto Sand::clear() -> void
{
    std::ranges::fill(image_.pixels(), Empty);
    grains_ = 0;
    moving_ = false;
    changed_ = true;
}

auto Sand::step() -> void
{
    if (!moving_)
    {
        return;
    }

    moving_ = false;
    reverse_ = !reverse_;

    // Work upward so a grain can move only once per tick. Alternate the scan
    // direction so neither side consistently wins a contested space.
    for (int y = image_.size().height - 2; y >= 0; --y)
    {
        auto row = Row(image_, y);
        auto below = Row(image_, y + 1);
        const auto width = std::size(row);

        for (std::size_t i = 0; i < width; ++i)
        {
            const auto x = reverse_ ? width - 1 - i : i;

            auto& grain = Cell(row, x);

            if (grain.a == 0)
            {
                continue;
            }

            if (const auto target = Destination(below, x, random_))
            {
                std::swap(grain, Cell(below, *target));
                moving_ = true;
            }
        }
    }

    changed_ = changed_ || moving_;
}
