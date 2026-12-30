#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

#include "exportPng.h"

#ifdef __EMSCRIPTEN__
// Copy the PNG before the C++ byte buffer goes out of scope.
// clang-format off
EM_JS(int, DownloadPng, (const void* bytes, int count, const char* stem), {
    try {
        const png = new Blob([HEAPU8.slice(bytes, bytes + count)], {type: 'image/png'});
        const link = document.createElement('a');
        link.href = URL.createObjectURL(png);
        link.download = UTF8ToString(stem) + '.png';
        setTimeout(() => URL.revokeObjectURL(link.href), 1000);
        link.click();
        return 1;
    } catch {
        return 0;
    }
});
// clang-format on
#endif

auto ExportPng(const fungl::Image& image, Png output) -> std::expected<void, fungl::Error>
{
    constexpr std::array stems{"pixel-painter", "pixel-painter-preview", "pixel-painter-window"};
    const auto* stem = stems[std::to_underlying(output)];
#ifdef __EMSCRIPTEN__
    auto png = image.encodePng();

    if (!png)
    {
        return std::unexpected{std::move(png.error())};
    }

    if (DownloadPng(std::data(*png), static_cast<int>(std::size(*png)), stem) == 0)
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::ImageSaveFailed, .message = "Could not start the PNG download"}};
    }

    return {};
#else
    // savePng replaces the destination, so pick a fresh name for each export.
    std::filesystem::path path{std::format("{}.png", stem)};
    std::error_code error;

    for (int number = 1; std::filesystem::exists(path, error); ++number)
    {
        path = std::format("{}-{}.png", stem, number);
    }

    if (error)
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::ImageSaveFailed, .message = error.message()}};
    }

    auto saved = image.savePng(path);

    if (saved)
    {
        std::cout << "Saved " << path << '\n';
    }

    return saved;
#endif
}
