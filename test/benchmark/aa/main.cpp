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
    constexpr std::size_t Blocks = 16;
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

    [[nodiscard]] auto Time(fungl::Size size, std::span<aa::Renderer> renderers, std::span<const Panel> panels) -> std::expected<void, fungl::Error>
    {
        for (const auto block : std::views::iota(0UZ, Blocks))
        {
            // Rotate the starting method so each occupies every position twice.
            for (const auto position : std::views::iota(0UZ, std::size(Cases)))
            {
                const auto index = (block + position) % std::size(Cases);
                auto& renderer = renderers[index];

                if (auto warm = Measure(renderer, panels.first(Warmup)); !warm)
                {
                    return std::unexpected{std::move(warm.error())};
                }

                const auto time = Measure(renderer, panels);

                if (!time)
                {
                    return std::unexpected{time.error()};
                }

                std::cout << std::format("{},{},{},timing,{},{:.4f},,,,,\n", size.width, size.height, Cases[index].name, block, *time);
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

    [[nodiscard]] auto Evaluate(fungl::Size size, std::span<aa::Renderer> renderers, std::span<const Panel> panels,
                                const std::filesystem::path& directory) -> std::expected<void, fungl::Error>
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

            for (auto&& [work, renderer] : std::views::zip(Cases, renderers))
            {
                const auto quality = Check(renderer, pair, work.name, output);

                if (!quality)
                {
                    return std::unexpected{quality.error()};
                }

                std::cout << std::format("{},{},{},quality,{},,{},{:.4f},{:.4f},{},{:.4f}\n", size.width, size.height, work.name, frame,
                                         quality->active, quality->mae, quality->rms, quality->peak, quality->motionRms);
            }
        }

        return {};
    }

    [[nodiscard]] auto Run(fungl::Size size, const std::filesystem::path& directory) -> std::expected<void, fungl::Error>
    {
        std::vector<Panel> panels;

        for (const auto frame : std::views::iota(0UZ, Frames))
        {
            panels.push_back(aa::Panel(size, frame));
        }

        std::vector<aa::Renderer> renderers;

        for (const auto& work : Cases)
        {
            auto renderer = aa::Renderer::create(size, work.geometry, work.sampling);

            if (!renderer)
            {
                return std::unexpected{std::move(renderer.error())};
            }

            renderers.push_back(std::move(*renderer));
        }

        if (auto timed = Time(size, renderers, panels); !timed)
        {
            return timed;
        }

        return Evaluate(size, renderers, panels, directory);
    }
}

auto main(int argc, char** argv) -> int
try
{
    const std::span args{argv, static_cast<std::size_t>(argc)};
    std::filesystem::path directory;

    if (argc == 3 && std::string_view{args[1]} == "--images")
    {
        directory = args[2];
        std::filesystem::create_directories(directory);
    }
    else if (argc != 1)
    {
        std::cerr << "Usage: fungl-aa-benchmark [--images directory]\n";
        return 1;
    }

    std::cout << "width,height,method,case,index,completed_us,active,mae,rms,peak,motion_rms\n";

    for (const auto size : Sizes)
    {
        if (const auto result = Run(size, directory); !result)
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
