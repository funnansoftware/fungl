#pragma once

import std;

namespace test
{
#ifndef __EMSCRIPTEN__
    [[nodiscard]] auto FontPath() -> std::filesystem::path;
#endif
    [[nodiscard]] auto FontData() noexcept -> std::span<const std::byte>;
}
