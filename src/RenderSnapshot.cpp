module fungl:render_snapshot;

import std;
import :error;
import :graphics;
import :render_geometry;
import :render_list;
import :material_run;

namespace fungl::detail
{
    struct RenderSnapshot
    {
        // Layout identity scopes the revision numbers, even for untextured geometry.
        struct Layout
        {
            std::size_t count{};
            std::vector<MaterialRun> materials;
            std::expected<void, Error> status;
            std::size_t errorTriangle{std::numeric_limits<std::size_t>::max()};

            auto append(const RenderGeometry& geometry) -> void
            {
                // Visible entries arrive in painter's order, including empty captures.
                if (status)
                {
                    status = geometry.status();

                    // A composite capture can draw before and after its first failure.
                    // Only earlier triangles can report a shader mismatch first.
                    if (!status)
                    {
                        errorTriangle = count + geometry.errorTriangle();
                    }
                }

                for (auto run : geometry.materials())
                {
                    run.firstTriangle += count;

                    if (!std::empty(materials))
                    {
                        auto& last = materials.back();

                        if (last.firstTriangle + last.triangleCount == run.firstTriangle && last.source == run.source)
                        {
                            last.triangleCount += run.triangleCount;
                            continue;
                        }
                    }

                    materials.push_back(std::move(run));
                }

                count += geometry.count();
            }
        };

        // Each page holds 12 KiB of vertices.
        static constexpr std::size_t PageSize = 128;
        using Page = std::vector<Triangle>;

        std::shared_ptr<const Layout> layout;
        std::uint64_t revision{1};
        std::vector<std::shared_ptr<Page>> pages;
        // A window may skip revisions. Track the last write to each page.
        std::vector<std::uint64_t> modified;

        // Prepare all shared storage before any geometry is generated. A page
        // may be shared even when no other frame holds this particular table.
        auto prepare(std::size_t first, std::size_t count) -> void
        {
            if (count == 0)
            {
                return;
            }

            const auto last = (first + count - 1) / PageSize;

            for (const auto index : std::views::iota(first / PageSize, last + 1))
            {
                auto& page = pages[index];
                auto& stamp = modified[index];

                if (stamp == revision)
                {
                    continue;
                }

                if (page.use_count() > 1)
                {
                    page = std::make_shared<Page>(*page);
                }

                stamp = revision;
            }
        }
    };
}
