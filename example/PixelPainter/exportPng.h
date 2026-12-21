#pragma once

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

import std;
import fungl;

#ifdef __EMSCRIPTEN__
// Copy the PNG before the C++ byte buffer goes out of scope.
// clang-format off
EM_JS(int, downloadPng, (const void* bytes, int count), {
    try {
        const png = new Blob([HEAPU8.slice(bytes, bytes + count)], {type: 'image/png'});
        const link = document.createElement('a');
        link.href = URL.createObjectURL(png);
        link.download = 'pixel-painter.png';
        setTimeout(() => URL.revokeObjectURL(link.href), 1000);
        link.click();
        return 1;
    } catch {
        return 0;
    }
});
// clang-format on
#endif

[[nodiscard]] inline auto exportPng(const fungl::Image& image) -> std::expected<void, fungl::Error>
{
#ifdef __EMSCRIPTEN__
    auto png = image.encodePng();

    if (!png)
    {
        return std::unexpected{std::move(png.error())};
    }

    if (!downloadPng(std::data(*png), static_cast<int>(std::size(*png))))
    {
        return std::unexpected{fungl::Error{fungl::ErrorCode::ImageSaveFailed, "Could not start the PNG download"}};
    }

    return {};
#else
    // savePng replaces the destination, so pick a fresh name for each export.
    std::filesystem::path path{"pixel-painter.png"};
    std::error_code error;

    for (int number = 1; std::filesystem::exists(path, error); ++number)
    {
        path = "pixel-painter-" + std::to_string(number) + ".png";
    }

    if (error)
    {
        return std::unexpected{fungl::Error{fungl::ErrorCode::ImageSaveFailed, error.message()}};
    }

    auto saved = image.savePng(path);

    if (saved)
    {
        std::cout << "Saved " << path << '\n';
    }

    return saved;
#endif
}
