#include "SceneWorkload.h"
#include "support/WindowTestAccess.h"

namespace
{
    using Clock = std::chrono::steady_clock;
    using Motion = SceneWorkload::Motion;
    constexpr std::size_t Blocks = 8;
    constexpr std::size_t Warmup = 32;
    constexpr std::size_t Frames = 64;
    static_assert(Warmup % 2 == 0 && Frames % 2 == 0);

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
    using Results = std::array<Samples, std::size(Cases)>;

    [[nodiscard]] auto Measure(fungl::RenderTexture& target, SceneWorkload& world, std::size_t views, Motion motion, std::size_t frames)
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

    [[nodiscard]] auto Run(std::size_t views, Results& results, std::size_t block) -> std::expected<std::string, fungl::Error>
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

        // Exclude target initialization from the first draw.
        if (auto idle = test::WaitForGpu(*target); !idle)
        {
            return std::unexpected{std::move(idle.error())};
        }

        for (auto&& [work, samples] : std::views::zip(Cases, results))
        {
            if (work.frames != 1)
            {
                if (auto warm = Measure(*target, *world, views, work.motion, Warmup); !warm)
                {
                    return std::unexpected{std::move(warm.error())};
                }
            }

            auto sample = Measure(*target, *world, views, work.motion, work.frames);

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

    auto Report(std::string_view driver, const std::array<Results, 2>& results, bool csv) -> void
    {
        if (csv)
        {
            std::cout << "driver,case,views,block,frames,edit_us,record_us,display_us,completed_us,draws,uploads,vertex_bytes\n";
        }
        else
        {
            std::cout << std::format("{}  {}x{}  {} paired blocks  {} warmup + {} measured frames (first = 1)\n", driver, SceneWorkload::Extent.width,
                                     SceneWorkload::Extent.height, Blocks, Warmup, Frames);
            std::cout << "Median per frame (us)\n"
                         "case     views      edit    record   display   completed   draws   uploads   vertex bytes\n";
        }

        for (const auto& [work, single, split] : std::views::zip(Cases, results.front(), results.back()))
        {
            for (const auto views : {1, 2})
            {
                const auto& samples = views == 1 ? single : split;

                if (csv)
                {
                    for (const auto& [block, s] : std::views::zip(std::views::iota(1UZ), samples))
                    {
                        std::cout << std::format("{},{},{},{},{},{:.6f},{:.6f},{:.6f},{:.6f},{},{},{}\n", driver, work.name, views, block,
                                                 work.frames, s.edit, s.record, s.display, s.completed, s.draws, s.uploads, s.bytes);
                    }
                }
                else
                {
                    std::cout << std::format("{:8} {:5} {:9.2f} {:9.2f} {:9.2f} {:11.2f} {:7.0f} {:9.0f} {:14.0f}\n", work.name, views,
                                             Median(samples, &Sample::edit), Median(samples, &Sample::record), Median(samples, &Sample::display),
                                             Median(samples, &Sample::completed), Median(samples, &Sample::draws), Median(samples, &Sample::uploads),
                                             Median(samples, &Sample::bytes));
                }
            }
        }
    }
}

auto main(int argc, char** argv) -> int
try
{
    const std::span args{argv, static_cast<std::size_t>(argc)};
    const bool csv = argc == 2 && std::string_view{args.back()} == "--csv";

    if (argc != 1 && !csv)
    {
        std::cerr << "Usage: fungl-scene-benchmark [--csv]\n";
        return 1;
    }

    std::array<Results, 2> results{};
    std::string driver;

    for (const auto block : std::views::iota(0UZ, Blocks))
    {
        // Alternate which view count goes first in each pair.
        for (const auto index : {block % 2, 1 - (block % 2)})
        {
            auto run = Run(index + 1, results[index], block);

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

    Report(driver, results, csv);
    return 0;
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
