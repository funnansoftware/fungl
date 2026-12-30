#pragma once

#include "Instrument.h"

namespace aa
{
    struct Quality
    {
        // Pixels with nonzero RGB in either reference frame, independent of the method being measured.
        std::size_t active{};
        double mae{};
        double rms{};
        int peak{};
        double motionRms{};
        fungl::Image difference;
    };

    [[nodiscard]] auto Reference(fungl::Size size, std::span<const Stroke> strokes) -> std::expected<fungl::Image, fungl::Error>;

    // Measure first-frame RGB error and the error in the change between frames, in byte values.
    [[nodiscard]] auto Compare(const fungl::Image& reference, const fungl::Image& actual, const fungl::Image& nextReference,
                               const fungl::Image& nextActual) -> std::expected<Quality, fungl::Error>;
}
