#include "Quality.h"

namespace aa
{
    namespace
    {
        constexpr std::size_t Grid = 8;
        constexpr float ChannelMax = std::numeric_limits<std::uint8_t>::max();
        using Samples = std::array<fungl::Color, Grid * Grid>;
        using Row = std::map<int, Samples>;

        // Blend each subpixel separately so overlapping strokes preserve painter order.
        auto Paint(Samples& samples, fungl::Point origin, fungl::Color ink, const auto& outside) -> void
        {
            for (auto&& [i, sample] : std::views::zip(std::views::iota(0UZ), samples))
            {
                const auto row = i / Grid;
                const fungl::Point offset{.x = (static_cast<float>(i % Grid) + 0.5F) / Grid, .y = (static_cast<float>(row) + 0.5F) / Grid};

                if (outside(origin + offset) <= 0)
                {
                    sample.r += (ink.r - sample.r) * ink.a;
                    sample.g += (ink.g - sample.g) * ink.a;
                    sample.b += (ink.b - sample.b) * ink.a;
                }
            }
        }

        auto Rasterize(Row& row, const Stroke& stroke, int y, fungl::Size size) -> void
        {
            const auto start = stroke.start;
            const auto end = stroke.radius > 0 ? start : stroke.end;
            const float half = stroke.width * 0.5F;
            const float extent = stroke.radius + half;
            const auto top = static_cast<float>(y);

            if (top + 1 <= std::min(start.y, end.y) - extent || top >= std::max(start.y, end.y) + extent || half <= 0)
            {
                return;
            }

            const float length = fungl::Distance(start, end);

            if (stroke.radius == 0 && length == 0)
            {
                return;
            }

            const auto direction = length > 0 ? (end - start) / length : fungl::Point{};

            // Test ideal circles and flat-ended rectangles independently of the GPU mesh.
            const auto outside = [&](fungl::Point point)
            {
                const auto delta = point - start;

                if (stroke.radius > 0)
                {
                    return std::abs(std::sqrt(fungl::LengthSquared(delta)) - stroke.radius) - half;
                }

                const float along = fungl::Dot(delta, direction);
                return std::max({-along, along - length, std::abs(fungl::Cross(delta, direction)) - half});
            };

            const int left = std::max(0, static_cast<int>(std::floor(std::min(start.x, end.x) - extent)));
            const int right = std::min(size.width, static_cast<int>(std::ceil(std::max(start.x, end.x) + extent)));
            constexpr float halfDiagonal = std::numbers::sqrt2_v<float> * 0.5F;
            constexpr fungl::Point center{.x = 0.5F, .y = 0.5F};

            for (int x = left; x < right; ++x)
            {
                const fungl::Point corner{.x = static_cast<float>(x), .y = top};

                if (outside(corner + center) <= halfDiagonal)
                {
                    Paint(row[x], corner, stroke.color, outside);
                }
            }
        }

        [[nodiscard]] auto Resolve(const Samples& samples) -> fungl::Pixel
        {
            fungl::Color total;

            for (const auto& sample : samples)
            {
                total.r += sample.r;
                total.g += sample.g;
                total.b += sample.b;
            }

            const auto channel = [](float sum) { return static_cast<std::uint8_t>(std::lround(sum * ChannelMax / (Grid * Grid))); };
            return {.r = channel(total.r), .g = channel(total.g), .b = channel(total.b)};
        }

        [[nodiscard]] auto Lit(fungl::Pixel pixel) -> bool
        {
            return pixel.r != 0 || pixel.g != 0 || pixel.b != 0;
        }
    }

    auto Reference(fungl::Size size, std::span<const Stroke> strokes) -> std::expected<fungl::Image, fungl::Error>
    {
        auto image = fungl::Image::create(size);

        if (!image)
        {
            return image;
        }

        // Store 64 samples only for pixels near a stroke, one scanline at a time.
        const auto width = static_cast<std::size_t>(size.width);

        for (int y = 0; y < size.height; ++y)
        {
            Row row;

            for (const auto& stroke : strokes)
            {
                Rasterize(row, stroke, y, size);
            }

            const auto pixels = image->pixels().subspan(static_cast<std::size_t>(y) * width, width);

            for (const auto& [x, samples] : row)
            {
                pixels[static_cast<std::size_t>(x)] = Resolve(samples);
            }
        }

        return image;
    }

    auto Compare(const fungl::Image& reference, const fungl::Image& actual, const fungl::Image& nextReference, const fungl::Image& nextActual)
        -> std::expected<Quality, fungl::Error>
    {
        for (const auto* image : {&reference, &actual, &nextReference, &nextActual})
        {
            if (image->size() != reference.size() || std::ranges::none_of(image->pixels(), Lit))
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "Blank or mismatched instrument frame"}};
            }
        }

        auto difference = fungl::Image::create(reference.size());

        if (!difference)
        {
            return std::unexpected{std::move(difference.error())};
        }

        Quality result{.difference = std::move(*difference)};
        const auto frames =
            std::views::zip(reference.pixels(), actual.pixels(), nextReference.pixels(), nextActual.pixels(), result.difference.pixels());

        for (auto&& [ideal, rendered, nextIdeal, nextRendered, diff] : frames)
        {
            // Count reference pixels only, but penalize false positives anywhere in the output.
            if (Lit(ideal) || Lit(nextIdeal))
            {
                ++result.active;
            }
            else if (!Lit(rendered) && !Lit(nextRendered))
            {
                continue;
            }

            const auto measure = [&](auto channel)
            {
                const int error = rendered.*channel - ideal.*channel;
                const int change = (nextRendered.*channel - nextIdeal.*channel) - error;
                result.mae += std::abs(error);
                result.rms += error * error;
                result.peak = std::max(result.peak, std::abs(error));
                result.motionRms += change * change;
                return static_cast<std::uint8_t>(std::abs(error));
            };
            diff = {.r = measure(&fungl::Pixel::r), .g = measure(&fungl::Pixel::g), .b = measure(&fungl::Pixel::b)};
        }

        constexpr double channels = 3;
        const double count = channels * static_cast<double>(result.active);
        result.mae /= count;
        result.rms = std::sqrt(result.rms / count);
        result.motionRms = std::sqrt(result.motionRms / count);
        return result;
    }
}
