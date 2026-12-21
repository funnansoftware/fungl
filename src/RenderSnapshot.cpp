module fungl:render_snapshot;

import std;
import :graphics;
import :render_list;
import :texture_run;

namespace fungl::detail
{
    // Each page holds 12 KiB of vertices. Windows compare page identity to find changed regions.
    struct RenderSnapshot
    {
        static constexpr std::size_t PageSize = 128;
        using Page = std::vector<Triangle>;

        std::vector<std::shared_ptr<Page>> pages;
        // Bindings and offsets are immutable until a structural edit rebuilds the layout.
        std::shared_ptr<const std::vector<TextureRun>> textures;
        std::size_t count{};
    };
}
