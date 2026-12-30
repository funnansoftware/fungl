#include "SceneWorkload.h"
#include "support/WindowTestAccess.h"

namespace
{
    using Clock = std::chrono::steady_clock;
    using Grid = SceneWorkload::Grid;
    using Motion = SceneWorkload::Motion;
    constexpr std::size_t Blocks = 8;
    constexpr std::size_t Warmup = 32;
    constexpr std::size_t Frames = 64;
    // Complete every move/reset pair and every four-frame trip away from the edited tile.
    static_assert(Warmup % 4 == 0 && Frames % 4 == 0);

    struct Case
    {
        std::string_view name;
        Motion motion;
        std::size_t frames = Frames;
    };

    constexpr std::array Cases{
        Case{.name = "first", .motion = Motion::Still, .frames = 1},
        Case{.name = "still", .motion = Motion::Still},
        Case{.name = "pan", .motion = Motion::Pan},
        Case{.name = "center", .motion = Motion::Center},
        Case{.name = "corner", .motion = Motion::Corner},
        Case{.name = "groups", .motion = Motion::Groups},
        Case{.name = "nested", .motion = Motion::Nested},
        Case{.name = "batched", .motion = Motion::Batched},
    };

    constexpr std::array OffscreenCases{
        Case{.name = "first", .motion = Motion::Still, .frames = 1},
        Case{.name = "still", .motion = Motion::Still},
        Case{.name = "pan", .motion = Motion::Pan},
        Case{.name = "center", .motion = Motion::Center},
        Case{.name = "hidden", .motion = Motion::Hidden},
        Case{.name = "return", .motion = Motion::Return},
    };

    struct Configuration
    {
        std::size_t views;
        Grid grid = Grid::Single;
    };

    constexpr std::array ViewPair{Configuration{.views = 1}, Configuration{.views = 2}};
    constexpr std::array PanelPair{Configuration{.views = 2, .grid = Grid::Control}, Configuration{.views = 2, .grid = Grid::Large}};

    struct Sample
    {
        double edit;
        double record;
        double display;
        double completed;
        double draws;
        double uploads;
        double bytes;
    };

    using Samples = std::array<Sample, Blocks>;

    [[nodiscard]] auto Measure(fungl::RenderTexture& target, SceneWorkload& world, std::size_t views, const auto& motion, std::size_t frames)
        -> std::expected<Sample, fungl::Error>
    {
        Clock::duration edit{};
        Clock::duration record{};
        Clock::duration display{};
        test::RenderStats totals;
        const auto start = Clock::now();

        for (const auto frame : std::views::iota(0UZ, frames))
        {
            const auto before = Clock::now();

            if (auto result = world.edit(motion, frame); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            const auto edited = Clock::now();
            world.draw(target, views);
            const auto recorded = Clock::now();

            if (auto result = target.display(); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            display += Clock::now() - recorded;
            record += recorded - edited;
            edit += edited - before;
            const auto stats = test::LastRenderStats(target);
            totals.draws += stats.draws;
            totals.uploads += stats.uploads;
            totals.uploadBytes += stats.uploadBytes;
        }

        // Drain once per block so queued frames count toward throughput without serializing every frame.
        if (auto idle = test::WaitForGpu(target); !idle)
        {
            return std::unexpected{std::move(idle.error())};
        }

        const auto elapsed = Clock::now() - start;
        const auto count = static_cast<double>(frames);
        const auto mean = [count](Clock::duration time) { return std::chrono::duration<double, std::micro>{time}.count() / count; };
        return Sample{.edit = mean(edit),
                      .record = mean(record),
                      .display = mean(display),
                      .completed = mean(elapsed),
                      .draws = static_cast<double>(totals.draws) / count,
                      .uploads = static_cast<double>(totals.uploads) / count,
                      .bytes = static_cast<double>(totals.uploadBytes) / count};
    }

    [[nodiscard]] auto MeasureCase(fungl::RenderTexture& target, SceneWorkload& world, std::size_t views, const auto& motion,
                                   std::size_t frames = Frames) -> std::expected<Sample, fungl::Error>
    {
        if (frames != 1)
        {
            if (auto warm = Measure(target, world, views, motion, Warmup); !warm)
            {
                return std::unexpected{std::move(warm.error())};
            }
        }

        return Measure(target, world, views, motion, frames);
    }

    template <std::size_t N>
    [[nodiscard]] auto Run(Configuration config, const std::array<Case, N>& cases, std::array<Samples, N>& results, std::size_t block)
        -> std::expected<std::string, fungl::Error>
    {
        auto target = fungl::RenderTexture::create(SceneWorkload::Extent);

        if (!target)
        {
            return std::unexpected{std::move(target.error())};
        }

        auto world = SceneWorkload::create(config.grid);

        if (!world)
        {
            return std::unexpected{std::move(world.error())};
        }

        // Exclude target initialization from the first draw.
        if (auto idle = test::WaitForGpu(*target); !idle)
        {
            return std::unexpected{std::move(idle.error())};
        }

        for (auto&& [work, samples] : std::views::zip(cases, results))
        {
            auto sample = MeasureCase(*target, *world, config.views, work.motion, work.frames);

            if (!sample)
            {
                return std::unexpected{std::move(sample.error())};
            }

            samples[block] = *sample;
        }

        return std::string{test::GpuDriver(*target)};
    }

    [[nodiscard]] auto Median(Samples samples, double Sample::* field) -> double
    {
        std::ranges::sort(samples, {}, field);
        return std::midpoint(samples[(Blocks / 2) - 1].*field, samples[Blocks / 2].*field);
    }

    auto ReportSample(const Sample& sample, std::size_t views, std::size_t block, std::size_t frames) -> void
    {
        std::cout << std::format("{},{},{},{:.6f},{:.6f},{:.6f},{:.6f},{},{},{}\n", views, block, frames, sample.edit, sample.record, sample.display,
                                 sample.completed, sample.draws, sample.uploads, sample.bytes);
    }

    constexpr std::string_view SampleColumns = "views,block,frames,edit_us,record_us,display_us,completed_us,draws,uploads,vertex_bytes\n";

    auto ReportHeader(std::string_view driver, bool offscreen, bool csv) -> void
    {
        if (csv)
        {
            std::cout << "driver,case," << (offscreen ? "panels," : "") << SampleColumns;
        }
        else
        {
            std::cout << std::format("{}  {}x{}  {} paired blocks  {} warmup + {} measured frames (first = 1)\n", driver, SceneWorkload::Extent.width,
                                     SceneWorkload::Extent.height, Blocks, Warmup, Frames);
            std::cout << (offscreen ? "Two views, 512x512 panels. Median per frame (us)\ncase    panels" : "Median per frame (us)\ncase     views")
                      << "      edit    record   display   completed   draws   uploads   vertex bytes\n";
        }
    }

    template <std::size_t N>
    auto Report(std::string_view driver, const std::array<Configuration, 2>& configs, const std::array<Case, N>& cases,
                const std::array<std::array<Samples, N>, 2>& results, bool csv) -> void
    {
        const bool offscreen = configs.front().grid != Grid::Single;
        ReportHeader(driver, offscreen, csv);

        for (auto&& [index, work] : std::views::zip(std::views::iota(0UZ), cases))
        {
            for (const auto& [config, data] : std::views::zip(configs, results))
            {
                const auto& samples = data[index];

                if (csv)
                {
                    for (const auto& [block, s] : std::views::zip(std::views::iota(1UZ), samples))
                    {
                        std::cout << driver << ',' << work.name << ',';

                        if (offscreen)
                        {
                            std::cout << static_cast<std::size_t>(config.grid) << ',';
                        }

                        ReportSample(s, config.views, block, work.frames);
                    }
                }
                else
                {
                    const auto count = offscreen ? std::to_underlying(config.grid) : config.views;
                    std::cout << std::format("{:8} {:5} {:9.2f} {:9.2f} {:9.2f} {:11.2f} {:7.0f} {:9} {:14.0f}\n", work.name, count,
                                             Median(samples, &Sample::edit), Median(samples, &Sample::record), Median(samples, &Sample::display),
                                             Median(samples, &Sample::completed), Median(samples, &Sample::draws), Median(samples, &Sample::uploads),
                                             Median(samples, &Sample::bytes));
                }
            }
        }
    }

    template <std::size_t N>
    auto Compare(const std::array<Configuration, 2>& configs, const std::array<Case, N>& cases, bool csv) -> int
    {
        std::array<std::array<Samples, N>, 2> results{};
        std::string driver;

        for (const auto block : std::views::iota(0UZ, Blocks))
        {
            // Alternate which configuration goes first in each pair.
            for (const auto index : {block % 2, 1 - (block % 2)})
            {
                auto run = Run(configs[index], cases, results[index], block);

                if (!run)
                {
                    std::cerr << run.error().message << '\n';
                    return 1;
                }

                if (!std::empty(driver) && *run != driver)
                {
                    std::cerr << "GPU driver changed during benchmark\n";
                    return 1;
                }

                driver = std::move(*run);
            }
        }

        Report(driver, configs, cases, results, csv);
        return 0;
    }

    constexpr std::size_t SweepViews = 2;
    constexpr std::array TileCounts{1UZ, 2UZ, 3UZ, 4UZ, 5UZ, 6UZ, 8UZ, 16UZ, 64UZ, 256UZ};

    [[nodiscard]] auto CompareEdits(fungl::RenderTexture& target, SceneWorkload& world, std::size_t tiles, std::size_t levels, bool csv)
        -> std::expected<void, fungl::Error>
    {
        Samples individual{};
        Samples batched{};
        Samples saved{};

        for (const auto block : std::views::iota(0UZ, Blocks))
        {
            // Each half ends at the initial pose. Alternate which method runs on it first.
            const bool batchFirst = block % 2 != 0;

            for (const bool batch : {batchFirst, !batchFirst})
            {
                const SceneWorkload::Sweep sweep{.tiles = tiles, .levels = levels, .batched = batch};
                auto sample = MeasureCase(target, world, SweepViews, sweep);

                if (!sample)
                {
                    return std::unexpected{std::move(sample.error())};
                }

                (batch ? batched : individual)[block] = *sample;

                if (csv)
                {
                    std::cout << std::format("{},{},{},{},{},", test::GpuDriver(target), tiles, levels, batch ? "batched" : "individual",
                                             batch == batchFirst ? 1 : 2);
                    ReportSample(*sample, SweepViews, block + 1, Frames);
                }
            }

            saved[block].edit = individual[block].edit - batched[block].edit;
            saved[block].completed = individual[block].completed - batched[block].completed;
        }

        if (!csv)
        {
            std::cout << std::format("{:5} {:6} {:11.2f} {:9.2f} {:+11.2f} {:+12.2f}\n", tiles, levels, Median(individual, &Sample::edit),
                                     Median(batched, &Sample::edit), Median(saved, &Sample::edit), Median(saved, &Sample::completed));
        }

        return {};
    }

    [[nodiscard]] auto RunEdits(bool csv) -> std::expected<void, fungl::Error>
    {
        auto target = fungl::RenderTexture::create(SceneWorkload::Extent);

        if (!target)
        {
            return std::unexpected{std::move(target.error())};
        }

        auto world = SceneWorkload::create();

        if (!world)
        {
            return std::unexpected{std::move(world.error())};
        }

        if (csv)
        {
            std::cout << "driver,tiles,levels,method,order," << SampleColumns;
        }
        else
        {
            std::cout << std::format("{}  {} views  {} paired blocks  median us per frame (positive savings favor batching)\n",
                                     test::GpuDriver(*target), SweepViews, Blocks);
            std::cout << "tiles levels  individual   batched  edit saved  frame saved\n";
        }

        for (const auto levels : {1UZ, 2UZ, 4UZ})
        {
            for (const auto tiles : TileCounts)
            {
                if (auto result = CompareEdits(*target, *world, tiles, levels, csv); !result)
                {
                    return result;
                }
            }
        }

        return {};
    }
}

auto main(int argc, char** argv) -> int
try
{
    const std::span args{argv, static_cast<std::size_t>(argc)};
    const bool csv = argc >= 2 && std::string_view{args.back()} == "--csv";
    const auto count = argc - static_cast<int>(csv);
    const auto mode = count == 2 ? std::string_view{args[1]} : std::string_view{};

    if (count == 1)
    {
        return Compare(ViewPair, Cases, csv);
    }

    if (mode == "--offscreen")
    {
        return Compare(PanelPair, OffscreenCases, csv);
    }

    if (mode == "--edits")
    {
        if (auto result = RunEdits(csv); !result)
        {
            std::cerr << result.error().message << '\n';
            return 1;
        }

        return 0;
    }

    std::cerr << "Usage: fungl-scene-benchmark [--edits|--offscreen] [--csv]\n";
    return 1;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
catch (...)
{
    std::cerr << "Unexpected error in scene benchmark\n";
    return 1;
}
