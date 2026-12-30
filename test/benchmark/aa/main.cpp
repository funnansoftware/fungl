#include "Quality.h"
#include "Renderer.h"

namespace
{
    using Clock = std::chrono::steady_clock;
    using Micros = std::chrono::duration<double, std::micro>;
    using Panel = std::vector<aa::Stroke>;

    constexpr std::array Sizes{fungl::Size{.width = 1920, .height = 1080}, fungl::Size{.width = 2560, .height = 1440},
                               fungl::Size{.width = 3840, .height = 2160}};
    constexpr std::size_t Warmup = 64;
    constexpr std::size_t Frames = 192;
    constexpr std::size_t PanelBlocks = 16;
    constexpr std::size_t LineBlocks = 18;
    constexpr std::size_t Phases = 4;

    struct Case
    {
        std::string_view name;
        aa::Geometry geometry;
        aa::Sampling sampling{aa::Sampling::Single};
    };

    constexpr std::array Cases{Case{.name = "baseline", .geometry = aa::Geometry::Plain},
                               Case{.name = "msaa4", .geometry = aa::Geometry::Plain, .sampling = aa::Sampling::Multisampling},
                               Case{.name = "ssaa2x2", .geometry = aa::Geometry::Plain, .sampling = aa::Sampling::Supersampling},
                               Case{.name = "fine", .geometry = aa::Geometry::Fine},
                               Case{.name = "fine-msaa4", .geometry = aa::Geometry::Fine, .sampling = aa::Sampling::Multisampling},
                               Case{.name = "fine-ssaa2x2", .geometry = aa::Geometry::Fine, .sampling = aa::Sampling::Supersampling},
                               Case{.name = "fringe", .geometry = aa::Geometry::Fringe},
                               Case{.name = "analytic", .geometry = aa::Geometry::Analytic}};
    constexpr std::array LineCases{Case{.name = "baseline", .geometry = aa::Geometry::Plain},
                                   Case{.name = "analytic", .geometry = aa::Geometry::Analytic},
                                   Case{.name = "smooth", .geometry = aa::Geometry::Plain, .sampling = aa::Sampling::Smooth}};

    struct Method
    {
        std::string_view name;
        aa::Renderer renderer;
    };

    [[nodiscard]] auto Measure(aa::Renderer& renderer, std::span<const Panel> panels) -> std::expected<double, fungl::Error>
    {
        const auto start = Clock::now();

        for (const auto& strokes : panels)
        {
            if (auto result = renderer.draw(strokes); !result)
            {
                return std::unexpected{std::move(result.error())};
            }
        }

        // Charge all queued work to this block, without serializing individual frames.
        if (auto idle = renderer.output().waitIdle(); !idle)
        {
            return std::unexpected{std::move(idle.error())};
        }

        return Micros{Clock::now() - start}.count() / static_cast<double>(std::size(panels));
    }

    [[nodiscard]] auto Time(fungl::Size size, std::span<Method> methods, std::span<const Panel> panels, std::size_t blocks)
        -> std::expected<void, fungl::Error>
    {
        for (const auto block : std::views::iota(0UZ, blocks))
        {
            // Rotate the starting method so each occupies every position equally often.
            for (const auto position : std::views::iota(0UZ, std::size(methods)))
            {
                auto& [name, renderer] = methods[(block + position) % std::size(methods)];

                if (auto warm = Measure(renderer, panels.first(Warmup)); !warm)
                {
                    return std::unexpected{std::move(warm.error())};
                }

                const auto time = Measure(renderer, panels);

                if (!time)
                {
                    return std::unexpected{time.error()};
                }

                std::cout << std::format("{},{},{},timing,{},{:.4f},,,,,\n", size.width, size.height, name, block, *time);
            }
        }

        return {};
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

    struct Pair
    {
        std::span<const Panel, 2> panels;
        fungl::Image reference;
        fungl::Image nextReference;
    };

    [[nodiscard]] auto Check(aa::Renderer& renderer, const Pair& pair, std::string_view name, const std::filesystem::path& directory)
        -> std::expected<aa::Quality, fungl::Error>
    {
        const auto actual = renderer.capture(pair.panels.front());

        if (!actual)
        {
            return std::unexpected{actual.error()};
        }

        const auto next = renderer.capture(pair.panels.back());

        if (!next)
        {
            return std::unexpected{next.error()};
        }

        if (auto saved = Save(*actual, directory, name); !saved)
        {
            return std::unexpected{std::move(saved.error())};
        }

        auto quality = aa::Compare(pair.reference, *actual, pair.nextReference, *next);

        if (quality)
        {
            if (auto saved = Save(quality->difference, directory, std::format("{}-diff", name)); !saved)
            {
                return std::unexpected{std::move(saved.error())};
            }
        }

        return quality;
    }

    [[nodiscard]] auto Evaluate(fungl::Size size, std::span<Method> methods, std::span<const Panel> panels, const std::filesystem::path& directory)
        -> std::expected<void, fungl::Error>
    {
        for (const auto phase : std::views::iota(0UZ, Phases))
        {
            const auto frame = phase * Frames / Phases;
            auto reference = aa::Reference(size, panels[frame]);
            auto next = aa::Reference(size, panels[frame + 1]);

            if (!reference || !next)
            {
                return std::unexpected{reference ? next.error() : reference.error()};
            }

            // Keep one full-resolution set of inspection images. Measure all four pairs.
            const auto output = phase == 0 ? directory : std::filesystem::path{};

            if (auto saved = Save(*reference, output, "reference"); !saved)
            {
                return saved;
            }

            const Pair pair{.panels = panels.subspan(frame).first<2>(), .reference = std::move(*reference), .nextReference = std::move(*next)};

            for (auto& [name, renderer] : methods)
            {
                const auto quality = Check(renderer, pair, name, output);

                if (!quality)
                {
                    return std::unexpected{quality.error()};
                }

                std::cout << std::format("{},{},{},quality,{},,{},{:.4f},{:.4f},{},{:.4f}\n", size.width, size.height, name, frame, quality->active,
                                         quality->mae, quality->rms, quality->peak, quality->motionRms);
            }
        }

        return {};
    }

    [[nodiscard]] auto Run(fungl::Size size, const std::filesystem::path& directory, bool linesOnly) -> std::expected<void, fungl::Error>
    {
        std::vector<Panel> panels;

        for (const auto frame : std::views::iota(0UZ, Frames))
        {
            panels.push_back(aa::Panel(size, frame));

            if (linesOnly)
            {
                std::erase_if(panels.back(), [](const aa::Stroke& stroke) { return stroke.radius > 0; });
            }
        }

        const auto cases = linesOnly ? std::span<const Case>{LineCases} : std::span<const Case>{Cases};
        std::vector<Method> methods;

        for (const auto& work : cases)
        {
            auto renderer = aa::Renderer::create(size, work.geometry, work.sampling);

            if (!renderer)
            {
                return std::unexpected{std::move(renderer.error())};
            }

            methods.push_back({.name = work.name, .renderer = std::move(*renderer)});
        }

        if (auto timed = Time(size, methods, panels, linesOnly ? LineBlocks : PanelBlocks); !timed)
        {
            return timed;
        }

        return Evaluate(size, methods, panels, directory);
    }
}

auto main(int argc, char** argv) -> int
try
{
    auto args = std::span{argv, static_cast<std::size_t>(argc)}.subspan(1);
    std::filesystem::path directory;
    bool linesOnly{};

    while (!std::empty(args))
    {
        const std::string_view option{args.front()};
        args = args.subspan(1);

        if (option == "--lines" && !linesOnly)
        {
            linesOnly = true;
        }
        else if (option == "--images" && directory.empty() && !std::empty(args))
        {
            directory = args.front();
            args = args.subspan(1);
        }
        else
        {
            std::cerr << "Usage: fungl-aa-benchmark [--lines] [--images directory]\n";
            return 1;
        }
    }

    if (!directory.empty())
    {
        std::filesystem::create_directories(directory);
    }

    std::cout << "width,height,method,case,index,completed_us,active,mae,rms,peak,motion_rms\n";

    for (const auto size : Sizes)
    {
        if (const auto result = Run(size, directory, linesOnly); !result)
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
