#include "../aa/Quality.h"
#include "Workload.h"

namespace
{
    using paths::Method;
    using paths::Update;
    using Clock = std::chrono::steady_clock;
    using Micros = std::chrono::duration<double, std::micro>;

    constexpr std::array Sizes{fungl::Size{.width = 1920, .height = 1080}, fungl::Size{.width = 2560, .height = 1440},
                               fungl::Size{.width = 3840, .height = 2160}};
    constexpr auto Frames = 4 * paths::Phases;
    constexpr auto Blocks = 16UZ;

    struct Layout
    {
        std::string_view name;
        Method left;
        Method right;
    };

    constexpr std::array Layouts{Layout{.name = "analytic", .left = Method::Analytic, .right = Method::Analytic},
                                 Layout{.name = "mesh", .left = Method::Mesh, .right = Method::Mesh},
                                 Layout{.name = "analytic-mesh", .left = Method::Analytic, .right = Method::Mesh},
                                 Layout{.name = "mesh-analytic", .left = Method::Mesh, .right = Method::Analytic},
                                 Layout{.name = "stroke", .left = Method::Stroke, .right = Method::Stroke},
                                 Layout{.name = "fill", .left = Method::Fill, .right = Method::Fill}};

    struct Trial
    {
        paths::Scenario scenario;
        std::string_view layout;
        std::string_view mode;
    };

    [[nodiscard]] auto Trials() -> std::vector<Trial>
    {
        constexpr std::array modes{std::pair{Update::Replay, "replay"},         std::pair{Update::Transform, "transform"},
                                   std::pair{Update::Reposition, "reposition"}, std::pair{Update::Sparse, "sparse"},
                                   std::pair{Update::Rebuild, "rebuild"},       std::pair{Update::Prepared, "prepared"}};
        std::vector<Trial> trials;

        for (const auto& [update, mode] : modes)
        {
            for (const auto& [name, left, right] : Layouts)
            {
                if (update != Update::Prepared || left == Method::Stroke || left == Method::Fill)
                {
                    trials.push_back({.scenario = {.left = left, .right = right, .update = update}, .layout = name, .mode = mode});
                }
            }
        }

        return trials;
    }

    struct Timing
    {
        double edit{};
        double completed{};
    };

    [[nodiscard]] auto Measure(fungl::RenderTexture& target, paths::Workload& workload, std::span<const paths::Inputs> inputs, std::size_t frames)
        -> std::expected<Timing, fungl::Error>
    {
        Clock::duration edits{};
        const auto start = Clock::now();

        for (const auto frame : std::views::iota(0UZ, frames))
        {
            const auto phase = frame % std::size(inputs);
            const auto before = Clock::now();

            if (auto result = workload.edit(inputs[phase], phase); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            edits += Clock::now() - before;
            target.clear();
            workload.draw(target);

            if (auto displayed = target.display(); !displayed)
            {
                return std::unexpected{std::move(displayed.error())};
            }
        }

        // Include all submitted work without forcing each frame to run in isolation.
        if (auto idle = target.waitIdle(); !idle)
        {
            return std::unexpected{std::move(idle.error())};
        }

        const auto elapsed = Clock::now() - start;
        const auto count = static_cast<double>(frames);
        return Timing{.edit = Micros{edits}.count() / count, .completed = Micros{elapsed}.count() / count};
    }

    [[nodiscard]] auto Time(fungl::RenderTexture& target, fungl::Size size, std::span<const paths::Inputs> inputs)
        -> std::expected<void, fungl::Error>
    {
        const auto trials = Trials();

        for (const auto block : std::views::iota(0UZ, Blocks))
        {
            // Rotate and reverse trial order to distribute slow and fast cases.
            const auto first = block * std::size(trials) / Blocks;

            for (const auto position : std::views::iota(0UZ, std::size(trials)))
            {
                const auto offset = block % 2 == 0 ? position : std::size(trials) - 1 - position;
                const auto& [scenario, layout, mode] = trials[(first + offset) % std::size(trials)];
                // Release the prepared variants at the end of each trial so
                // their cached GPU buffers don't burden subsequent layouts.
                auto workload = paths::Workload::create(scenario, inputs);

                if (!workload)
                {
                    return std::unexpected{std::move(workload.error())};
                }

                // Visit every phase before measuring, including all prepared fills.
                if (auto warm = Measure(target, *workload, inputs, std::size(inputs)); !warm)
                {
                    return std::unexpected{std::move(warm.error())};
                }

                const auto sample = Measure(target, *workload, inputs, Frames);

                if (!sample)
                {
                    return std::unexpected{sample.error()};
                }

                std::cout << std::format("{},{},{},{},{},{},{:.4f},{:.4f},,,,,,\n", size.width, size.height, layout, mode, block + 1, Frames,
                                         sample->edit, sample->completed);
            }
        }

        return {};
    }

    [[nodiscard]] auto Capture(fungl::RenderTexture& target, paths::Workload& workload, const paths::Inputs& input, std::size_t phase)
        -> std::expected<fungl::Image, fungl::Error>
    {
        if (auto edit = workload.edit(input, phase); !edit)
        {
            return std::unexpected{std::move(edit.error())};
        }

        target.clear();
        workload.draw(target);
        return target.display().and_then([&] { return target.capture(); });
    }

    [[nodiscard]] auto Triangles(Layout layout, const paths::Frame& frame) -> std::expected<std::size_t, fungl::Error>
    {
        // Count the same public drawables outside the measurement loop.
        fungl::DrawList list;

        for (auto&& [index, contact] : std::views::zip(std::views::iota(0UZ), frame))
        {
            const auto glyph = paths::Prepare(index < paths::PerPanel ? layout.left : layout.right, contact);

            if (!glyph)
            {
                return std::unexpected{glyph.error()};
            }

            std::visit([&](const auto& shape) { list.draw(shape); }, *glyph);
        }

        if (auto status = list.status(); !status)
        {
            return std::unexpected{std::move(status.error())};
        }

        return std::size(list.triangles());
    }

    [[nodiscard]] auto Save(const fungl::Image& image, const std::filesystem::path& directory, std::string_view name)
        -> std::expected<void, fungl::Error>
    {
        if (directory.empty())
        {
            return {};
        }

        return image.savePng(directory / std::format("{}-{}.png", image.size().height, name));
    }

    [[nodiscard]] auto Check(fungl::RenderTexture& target, fungl::Size size, std::span<const paths::Inputs> inputs,
                             const std::filesystem::path& directory) -> std::expected<void, fungl::Error>
    {
        constexpr auto phase = paths::Phases / 4;
        const auto reference = [&](std::size_t index)
        {
            const auto strokes = inputs[index].changed | std::views::join | std::ranges::to<std::vector>();
            return aa::Reference(size, strokes);
        };
        const auto ideal = reference(phase);
        const auto next = reference(phase + 1);

        if (!ideal || !next)
        {
            return std::unexpected{!ideal ? ideal.error() : next.error()};
        }

        if (auto saved = Save(*ideal, directory, "reference"); !saved)
        {
            return saved;
        }

        for (const auto layout : Layouts)
        {
            const paths::Scenario scenario{.left = layout.left, .right = layout.right, .update = Update::Rebuild};
            auto workload = paths::Workload::create(scenario, inputs);

            if (!workload)
            {
                return std::unexpected{std::move(workload.error())};
            }

            const auto image = Capture(target, *workload, inputs[phase], phase);
            const auto later = Capture(target, *workload, inputs[phase + 1], phase + 1);

            if (!image || !later)
            {
                return std::unexpected{!image ? image.error() : later.error()};
            }

            const auto quality = aa::Compare(*ideal, *image, *next, *later);
            const auto triangles = Triangles(layout, inputs[phase].changed);

            if (!quality || !triangles)
            {
                return std::unexpected{!quality ? quality.error() : triangles.error()};
            }

            if (auto saved = Save(*image, directory, layout.name); !saved)
            {
                return saved;
            }

            if (auto saved = Save(quality->difference, directory, std::format("{}-diff", layout.name)); !saved)
            {
                return saved;
            }

            std::cout << std::format("{},{},{},quality,,,,,{},{},{:.4f},{:.4f},{},{:.4f}\n", size.width, size.height, layout.name, *triangles,
                                     quality->active, quality->mae, quality->rms, quality->peak, quality->motionRms);
        }

        return {};
    }

    [[nodiscard]] auto Run(fungl::Size size, const std::filesystem::path& directory, bool checkOnly) -> std::expected<void, fungl::Error>
    {
        auto target = fungl::RenderTexture::create(size);

        if (!target)
        {
            return std::unexpected{std::move(target.error())};
        }

        std::vector<paths::Inputs> inputs;

        for (const auto phase : std::views::iota(0UZ, paths::Phases))
        {
            inputs.push_back(paths::MakeInputs(size, phase));
        }

        if (!checkOnly)
        {
            if (auto result = Time(*target, size, inputs); !result)
            {
                return result;
            }
        }

        return Check(*target, size, inputs, directory);
    }
}

auto main(int argc, char** argv) -> int
try
{
    auto args = std::span{argv, static_cast<std::size_t>(argc)}.subspan(1);
    std::filesystem::path directory;
    bool checkOnly{};

    while (!std::empty(args))
    {
        const std::string_view option{args.front()};
        args = args.subspan(1);

        if (option == "--check" && !checkOnly)
        {
            checkOnly = true;
        }
        else if (option == "--images" && directory.empty() && !std::empty(args))
        {
            directory = args.front();
            args = args.subspan(1);
        }
        else
        {
            std::cerr << "Usage: fungl-path-benchmark [--check] [--images directory]\n";
            return 1;
        }
    }

    if (!directory.empty())
    {
        std::filesystem::create_directories(directory);
    }

    std::cout << "width,height,layout,mode,block,frames,edit_us,completed_us,triangles,active,mae,rms,peak,motion_rms\n";

    for (const auto size : Sizes)
    {
        if (const auto result = Run(size, directory, checkOnly); !result)
        {
            std::cerr << result.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
