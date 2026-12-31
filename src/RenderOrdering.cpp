module fungl:render_ordering;

import std;
import :blend_mode;
import :clip_rect;
import :shader_program;
import :texture_resource;
import :material_run;
import :view_schedule;

namespace fungl::detail
{
    // Scratch storage belongs to the list. A submitted frame only needs the
    // final draw indices and the immutable state and layout they refer to.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class RenderOrdering
    {
        using Draw = ViewSchedule::Draw;

        struct Interval
        {
            std::size_t first;
            std::size_t end;
        };

        struct Key
        {
            const BoundShader* shader{};
            const MaterialRun* material{};
            BlendMode blend{BlendMode::Alpha};
            std::optional<EdgeMode> analytic;

            [[nodiscard]] static auto coverage(const MaterialRun* run, EdgeMode edges) noexcept -> std::optional<EdgeMode>
            {
                const auto* shape = run != nullptr ? run->analytic() : nullptr;
                return shape != nullptr ? std::optional{shape->edges.value_or(edges)} : std::nullopt;
            }

            [[nodiscard]] auto samePipeline(Key other) const noexcept -> bool
            {
                const auto program = [](const BoundShader* binding) { return binding ? binding->program.get() : nullptr; };
                const auto input = [](const MaterialRun* run)
                { return std::pair{run ? run->source.index() : std::variant_npos, run != nullptr && run->hasPathBuffer()}; };
                return blend == other.blend && analytic == other.analytic && program(shader) == program(other.shader)
                       && input(material) == input(other.material)
                       && (shader != nullptr || IsPremultiplied(material) == IsPremultiplied(other.material));
            }

            [[nodiscard]] auto sameMaterial(Key other) const noexcept -> bool
            {
                return material == other.material || (material != nullptr && other.material != nullptr && material->sameSource(*other.material));
            }

            [[nodiscard]] auto parameters() const noexcept -> const BoundShader*
            {
                return shader != nullptr && !std::empty(shader->parameters) ? shader : nullptr;
            }

            [[nodiscard]] static auto sameParameters(const BoundShader* left, const BoundShader* right) noexcept -> bool
            {
                return left == right || (left != nullptr && right != nullptr && left->parameters == right->parameters);
            }
        };

        struct Cost
        {
            std::size_t pipelines{};
            std::size_t bindings{};

            Key last{};
            const BoundShader* uniform{};

            auto push(const BoundShader* parameters) noexcept -> void
            {
                if (parameters != nullptr && !Key::sameParameters(uniform, parameters))
                {
                    ++bindings;
                    uniform = parameters;
                }
            }

            auto bind(Key next) noexcept -> void
            {
                const bool changed = !last.samePipeline(next);

                if (changed)
                {
                    ++pipelines;
                }

                if (next.material != nullptr && (next.material->analytic() == nullptr || next.material->hasPathBuffer())
                    && (changed || !last.sameMaterial(next)))
                {
                    ++bindings;
                }

                last = next;
            }

            [[nodiscard]] auto improves(Cost original) const noexcept -> bool
            {
                return pipelines <= original.pipelines && pipelines + bindings < original.pipelines + original.bindings;
            }
        };

        struct Bucket
        {
            Key key;
            std::size_t pipeline{};
            std::size_t ordinal{};
            std::size_t count{};
        };

        std::vector<Interval> intervals_;
        std::vector<Draw> proposed_;
        std::vector<std::uint8_t> membership_;
        bool barrier_{};

        // Bound grouping work for scenes with many unique materials. An opt-in
        // run with too many keys may always fall back to its exact painter order.
        [[nodiscard]] auto group(std::span<const Draw> run, const auto& keyOf) -> bool
        {
            constexpr auto maxKeys = 64UZ;
            std::array<Bucket, maxKeys> buckets;
            std::size_t used{};
            membership_.clear();
            membership_.reserve(std::size(run));

            for (const auto& draw : run)
            {
                const auto key = keyOf(draw);
                auto pipeline = used;
                auto index = 0UZ;

                for (; index < used; ++index)
                {
                    const auto& bucket = buckets[index];

                    if (key.samePipeline(bucket.key))
                    {
                        pipeline = bucket.pipeline;

                        if (key.sameMaterial(bucket.key) && Key::sameParameters(key.shader, bucket.key.shader))
                        {
                            break;
                        }
                    }
                }

                if (index == used)
                {
                    if (used == maxKeys)
                    {
                        return false;
                    }

                    buckets[used] = {.key = key, .pipeline = pipeline, .ordinal = used, .count = 0};
                    ++used;
                }

                ++buckets[index].count;
                membership_.push_back(static_cast<std::uint8_t>(index));
            }

            // Order keys by first appearance. Scatter in source order within
            // each key, without comparing unrelated GPU addresses for ordering.
            auto keys = std::span{buckets}.first(used);
            std::ranges::sort(keys, {}, [](const Bucket& bucket) { return std::pair{bucket.pipeline, bucket.ordinal}; });
            std::array<std::size_t, maxKeys> next{};
            std::size_t offset{};

            for (const auto& bucket : keys)
            {
                next[bucket.ordinal] = offset;
                offset += bucket.count;
            }

            proposed_.resize(std::size(run));

            for (const auto& [draw, index] : std::views::zip(run, membership_))
            {
                proposed_[next[index]++] = draw;
            }

            return true;
        }

        [[nodiscard]] auto optimize(std::span<Draw> draws, std::size_t first, std::size_t end, const auto& keyOf, const auto& canDraw,
                                    bool& finalOnly) -> bool
        {
            const auto run = draws.subspan(first, end - first);

            if (std::size(run) < 3 || !group(run, keyOf))
            {
                return false;
            }

            // Both orders start with the same key. Find the next visible bind
            // and the nearest pushes, which can span several built-in draws.
            const auto initial = keyOf(run.front());
            const auto tail = draws.subspan(end);
            const auto next = std::ranges::find_if(tail, canDraw);
            const BoundShader* before{};
            const BoundShader* after{};

            if (std::ranges::any_of(run, [&](const Draw& draw) { return keyOf(draw).parameters() != nullptr; }))
            {
                for (auto i = first; i != 0 && !before; --i)
                {
                    if (canDraw(draws[i - 1]))
                    {
                        before = keyOf(draws[i - 1]).parameters();
                    }
                }

                for (auto i = next; i != std::end(tail) && !after; ++i)
                {
                    if (canDraw(*i))
                    {
                        after = keyOf(*i).parameters();
                    }
                }
            }

            const auto cost = [&](std::span<const Draw> order)
            {
                Cost result{.last = initial, .uniform = before};

                for (const auto& draw : order)
                {
                    const auto key = keyOf(draw);
                    result.bind(key);
                    result.push(key.parameters());
                }

                if (next != std::end(tail))
                {
                    result.bind(keyOf(*next));
                }

                result.push(after);
                return result;
            };

            const auto original = cost(run);
            auto grouped = cost(proposed_);

            if (!grouped.improves(original))
            {
                return false;
            }

            // A later submission might reuse the painter tail exactly. Keep
            // borderline savings only when this list finishes the frame.
            if (next == std::end(tail))
            {
                grouped.bind(original.last);
            }

            grouped.push(original.uniform);
            finalOnly |= !grouped.improves(original);
            std::ranges::copy(proposed_, std::begin(run));
            return true;
        }

        // Start with exactly the same contiguous draws as painter mode.
        // Never split a batch to move only some of its triangles.
        static auto appendPainterDraws(ViewSchedule& schedule, std::size_t count, std::span<const MaterialRun> materials) -> void
        {
            const auto& views = schedule.ranges;
            auto& draws = schedule.draws;
            draws.reserve(std::size(views));
            auto remaining = materials;

            for (const auto i : std::views::iota(0UZ, std::size(views)))
            {
                const auto limit = i + 1 < std::size(views) ? views[i + 1].firstTriangle : count;

                for (auto first = views[i].firstTriangle; first < limit;)
                {
                    auto end = limit;
                    const auto* material = NextMaterial(remaining, first, end, views[i].edges);
                    const auto index = material != nullptr ? std::size(materials) - std::size(remaining) : std::dynamic_extent;
                    draws.push_back({.first = first, .end = end, .view = i, .material = index});
                    first = end;
                }
            }
        }

    public:
        auto reset() noexcept -> void
        {
            intervals_.clear();
            barrier_ = true;
        }

        auto add(std::size_t first, std::size_t count, std::span<const MaterialRun> materials, bool beginsRun) -> void
        {
            // A leaf with multiple material runs or a mix of shapes and materials
            // is a barrier even if some of its triangles batch with a neighbor.
            if (count == 0 || (!std::empty(materials) && (std::size(materials) != 1 || materials.front().triangleCount != count)))
            {
                barrier_ = true;
                return;
            }

            if (beginsRun || barrier_ || intervals_.back().end != first)
            {
                intervals_.push_back({.first = first, .end = first + count});
            }
            else
            {
                intervals_.back().end += count;
            }

            barrier_ = false;
        }

        auto apply(ViewSchedule& schedule, std::size_t count, std::span<const MaterialRun> materials) -> void
        {
            if (std::empty(intervals_))
            {
                return;
            }

            appendPainterDraws(schedule, count, materials);
            const auto& views = schedule.ranges;
            auto& draws = schedule.draws;
            const auto keyOf = [&](const Draw& draw) -> Key
            {
                const auto& view = views[draw.view];
                const auto* material = draw.material == std::dynamic_extent ? nullptr : &materials[draw.material];
                return {.shader = ShaderAccess::get(view.shader),
                        .material = material,
                        .blend = view.blend,
                        .analytic = Key::coverage(material, view.edges)};
            };
            const auto canDraw = [&](const Draw& draw)
            {
                const auto& clip = views[draw.view].clip;
                return !clip || !clip->empty();
            };
            const auto eligible = [&](const Draw& draw)
            {
                const auto* shader = keyOf(draw).shader;
                return canDraw(draw) && (!shader || shader->program->reorderable);
            };
            auto cursor = 0UZ;
            bool changed{};

            for (const auto& interval : intervals_)
            {
                while (cursor < std::size(draws) && draws[cursor].first < interval.end)
                {
                    const auto& draw = draws[cursor];

                    if (draw.first < interval.first || draw.end > interval.end || !eligible(draw))
                    {
                        ++cursor;
                        continue;
                    }

                    const auto first = cursor++;
                    const auto& view = views[draw.view];

                    while (cursor < std::size(draws) && draws[cursor].end <= interval.end && eligible(draws[cursor]))
                    {
                        const auto& next = views[draws[cursor].view];

                        if (view.transform != next.transform || view.clip != next.clip)
                        {
                            break;
                        }

                        ++cursor;
                    }

                    changed |= optimize(draws, first, cursor, keyOf, canDraw, schedule.finalOnly);
                }
            }

            if (!changed)
            {
                draws.clear();
            }
        }
    };
}
