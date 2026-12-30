#pragma once

import std;
import fungl;

enum class Png : std::uint8_t
{
    Artwork,
    Preview,
    Screenshot
};

[[nodiscard]] auto ExportPng(const fungl::Image& image, Png output) -> std::expected<void, fungl::Error>;
