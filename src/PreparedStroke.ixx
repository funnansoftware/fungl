export module fungl:prepared_stroke;

import std;
import :draw_list;
import :edge_mode;
import :graphics;
import :material_run;

export namespace fungl::detail
{
    // The optional vector module prepares analytic quads once. A retained
    // instance shares both the local geometry and its edge-mode policy.
    class PreparedStroke
    {
        using Quad = std::array<Vertex, 4>;

    public:
        PreparedStroke(std::vector<Quad> quads, std::optional<EdgeMode> edges)
        {
            if (!std::empty(quads))
            {
                MaterialRun run{.triangleCount = 2 * std::size(quads), .source = MaterialRun::Analytic{.edges = edges}};
                data_ = std::make_shared<const Data>(Data{.quads = std::move(quads), .run = std::move(run)});
            }
        }

        auto draw(DrawList& list, Color color) const -> void
        {
            if (!data_)
            {
                return;
            }

            const auto edges = data_->run.analytic()->edges;

            for (auto quad : data_->quads)
            {
                // The other vertices carry shader parameters in their color fields.
                quad.front().color = color;
                list.drawAnalytic(quad, {.edges = edges ? edges : list.edges_});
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
