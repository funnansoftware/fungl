#include "Workload.h"

namespace paths
{
    namespace
    {
        using fungl::Point;

        [[nodiscard]] auto Direction(float angle) -> Point
        {
            return {.x = std::cos(angle), .y = std::sin(angle)};
        }

        [[nodiscard]] auto Marker(Point center, float scale, fungl::Color ink, float heading) -> Contact
        {
            constexpr float width = 2;
            constexpr float radius = 18;
            constexpr float variation = 3;
            constexpr float gap = 8;
            constexpr float leader = 36;
            const float extent = (radius + (variation * std::sin(heading))) * scale;
            const auto axis = Direction(heading);
            const auto start = center + axis * (extent + (gap * scale));
            return {aa::Stroke{.start = center, .end = center, .radius = extent, .width = width, .color = ink},
                    aa::Stroke{.start = start, .end = start + axis * (leader * scale), .width = width, .color = ink}};
        }

        [[nodiscard]] auto IsPath(Method method) noexcept -> bool
        {
            return method == Method::Stroke || method == Method::Fill;
        }
    }

    auto MakeInputs(fungl::Size size, std::size_t phase) -> Inputs
    {
        constexpr auto columns = 4UZ;
        constexpr auto rows = PerPanel / columns;
        static_assert(PerPanel % columns == 0);
        constexpr float turn = 2 * std::numbers::pi_v<float>;
        constexpr float designHeight = 1080;
        constexpr float travel = 8;
        constexpr fungl::Color cyan{.g = 0.92F, .b = 1};
        constexpr fungl::Color amber{.r = 1, .g = 0.7F, .b = 0.2F};
        constexpr auto amberInterval = 3UZ;
        const auto height = static_cast<float>(size.height);
        const float half = static_cast<float>(size.width) / 2;
        const float scale = height / designHeight;
        const float angle = turn * static_cast<float>(phase % Phases) / Phases;
        Inputs result;

        for (const auto index : std::views::iota(0UZ, PerPanel))
        {
            const auto row = index / columns;
            const Point slot{.x = (static_cast<float>(index % columns) + 0.5F) * half / columns,
                             .y = (static_cast<float>(row) + 0.5F) * height / rows};
            const float heading = turn * static_cast<float>(index) / PerPanel;
            const auto ink = index % amberInterval == 0 ? amber : cyan;
            const auto center = slot + Direction(heading + angle) * (travel * scale);
            result.moved[index] = Marker(center, scale, ink, heading);
            result.changed[index] = Marker(center, scale, ink, heading + angle);

            // Each half receives the same path, translated by half the target width.
            for (auto* frame : {&result.moved, &result.changed})
            {
                auto& other = (*frame)[index + PerPanel];
                other = (*frame)[index];

                for (auto& stroke : other)
                {
                    stroke.start.x += half;
                    stroke.end.x += half;
                }
            }
        }

        return result;
    }

    Workload::Workload(Scenario scenario) : scenario_{scenario}
    {
    }

    auto Workload::method(std::size_t index) const noexcept -> Method
    {
        return index < PerPanel ? scenario_.left : scenario_.right;
    }

    auto Workload::create(Scenario scenario, std::span<const Inputs> inputs) -> std::expected<Workload, fungl::Error>
    {
        if (std::empty(inputs))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Missing benchmark frames"}};
        }

        Workload workload{scenario};

        for (const auto index : std::views::iota(0UZ, Count))
        {
            const auto& contact = inputs.front().changed[index];
            const auto glyph = Prepare(workload.method(index), contact);

            if (!glyph)
            {
                return std::unexpected{glyph.error()};
            }

            workload.origins_[index] = contact.front().start;
            workload.ids_[index] = std::visit([&](const auto& shape) { return workload.list_.add(shape); }, *glyph);
        }

        if (scenario.update == Update::Prepared)
        {
            // Only vector paths own reusable prepared geometry. Instruments
            // instead generate triangles when RenderList captures the draw.
            if (!IsPath(scenario.left) || !IsPath(scenario.right))
            {
                return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Only paths can be prebuilt"}};
            }

            workload.prepared_.reserve(std::size(inputs) * Count);

            for (const auto& input : inputs)
            {
                for (const auto index : std::views::iota(0UZ, Count))
                {
                    auto glyph = Prepare(workload.method(index), input.changed[index]);

                    if (!glyph)
                    {
                        return std::unexpected{std::move(glyph.error())};
                    }

                    workload.prepared_.push_back(std::move(*glyph));
                }
            }
        }

        return workload;
    }

    auto Workload::edit(const Inputs& input, std::size_t phase) -> std::expected<void, fungl::Error>
    {
        if (scenario_.update == Update::Replay)
        {
            return {};
        }

        if (scenario_.update == Update::Prepared && phase >= std::size(prepared_) / Count)
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Missing prepared frame"}};
        }

        const auto step = scenario_.update == Update::Sparse ? PerPanel : 1UZ;

        for (const auto slot : std::views::iota(0UZ, Count / step))
        {
            const auto index = slot * step;
            const auto id = ids_[index];

            if (scenario_.update == Update::Transform)
            {
                const auto delta = input.moved[index].front().start - origins_[index];

                if (auto result = list_.setTransform(id, fungl::Transform2D::translation(delta)); !result)
                {
                    return result;
                }

                continue;
            }

            const auto replace = [&](const auto& shape) { return list_.update(id, shape); };

            if (scenario_.update == Update::Prepared)
            {
                if (auto result = std::visit(replace, prepared_[(phase * Count) + index]); !result)
                {
                    return result;
                }

                continue;
            }

            const auto& frame = scenario_.update == Update::Reposition ? input.moved : input.changed;
            auto glyph = Prepare(method(index), frame[index]);

            if (!glyph)
            {
                return std::unexpected{std::move(glyph.error())};
            }

            if (auto result = std::visit(replace, *glyph); !result)
            {
                return result;
            }
        }

        return {};
    }

    auto Workload::draw(fungl::RenderTexture& target) const -> void
    {
        target.draw(list_);
    }
}
