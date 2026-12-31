export module fungl:prepared_path;

import std;
import :draw_list;
import :edge_mode;
import :graphics;
import :material_run;

export namespace fungl::detail
{
    // The optional vector module prepares analytic quads once. A retained
    // instance shares both the local geometry and its edge-mode policy.
    class PreparedPath
    {
        using Quad = std::array<Vertex, 4>;

    public:
        PreparedPath(std::vector<Quad> quads, std::optional<EdgeMode> edges, std::shared_ptr<const PathRecords> path = nullptr)
        {
            if (!std::empty(quads))
            {
                MaterialRun run{.triangleCount = 2 * std::size(quads), .source = MaterialRun::Analytic{.edges = edges, .path = std::move(path)}};
                data_ = std::make_shared<const Data>(Data{.quads = std::move(quads), .run = std::move(run)});
            }
        }

        auto draw(DrawList& list, Color color) const -> void
        {
            if (!data_)
            {
                return;
            }

            auto shape = *data_->run.analytic();

            if (!shape.edges)
            {
                shape.edges = list.edges_;
            }

            for (auto quad : data_->quads)
            {
                // The other vertices carry shader parameters in their color fields.
                quad.front().color = color;
                list.drawAnalytic(quad, shape);
            }
        }

    private:
        friend struct RenderGeometry;

        struct Data
        {
            std::vector<Quad> quads;
            MaterialRun run;
        };

        [[nodiscard]] auto quads() const noexcept -> std::span<const Quad>
        {
            return data_ ? std::span{data_->quads} : std::span<const Quad>{};
        }

        std::shared_ptr<const Data> data_;
    };
}
