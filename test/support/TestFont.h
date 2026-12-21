#ifndef FUNGL_TEST_SUPPORT_TEST_FONT_H
#define FUNGL_TEST_SUPPORT_TEST_FONT_H

import std;

namespace test
{
#ifndef __EMSCRIPTEN__
    [[nodiscard]] auto FontPath() -> std::filesystem::path;
#endif
    [[nodiscard]] auto FontData() noexcept -> std::span<const std::byte>;
}

#endif
