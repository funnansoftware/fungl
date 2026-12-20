export module fungl:texture_run;

import std;
export import :texture;

namespace fungl::detail
{
    struct TextMask;

    // DrawList records runs that the renderer and texture bindings consume.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct TextureRun
    {
        using Source = std::variant<std::shared_ptr<const TextMask>, std::shared_ptr<const TextureResource>>;

        std::size_t firstTriangle{};
        std::size_t triangleCount{};
        Source source;
    };
}
