#pragma once

#include "LayoutSettings.h"

namespace panel
{
    [[nodiscard]] auto LoadLayout() -> std::expected<LayoutSettings, fungl::Error>;
    [[nodiscard]] auto SaveLayout(const LayoutSettings& settings) -> std::expected<void, fungl::Error>;

#ifndef __EMSCRIPTEN__
    [[nodiscard]] auto LoadLayoutFile(const std::filesystem::path& path) -> std::expected<LayoutSettings, fungl::Error>;
    [[nodiscard]] auto SaveLayoutFile(const std::filesystem::path& path, const LayoutSettings& settings) -> std::expected<void, fungl::Error>;
#endif
}
