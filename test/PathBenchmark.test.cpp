#include "Test.h"

#include "benchmark/aa/Quality.h"
#include "benchmark/paths/Workload.h"

namespace
{
    using paths::Method;
    using paths::Update;

    constexpr fungl::Size Size{.width = 960, .height = 540};
    constexpr auto Phase = paths::Phases / 4;

    [[nodiscard]] auto Sequence() -> std::vector<paths::Inputs>
    {
        std::vector<paths::Inputs> inputs;

        for (const auto phase : std::views::iota(0UZ, paths::Phases))
        {
            inputs.push_back(paths::MakeInputs(Size, phase));
        }

        return inputs;
    }

    [[nodiscard]] auto Capture(fungl::RenderTexture& target, std::span<const paths::Inputs> inputs, paths::Scenario scenario)
        -> std::expected<fungl::Image, fungl::Error>
    {
        auto workload = paths::Workload::create(scenario, inputs);

        if (!workload)
        {
            return std::unexpected{std::move(workload.error())};
        }

        // Submit the baseline first so edits exercise an existing retained snapshot.
        target.clear();
        workload->draw(target);

        if (auto displayed = target.display(); !displayed)
        {
            return std::unexpected{std::move(displayed.error())};
        }

        if (auto edit = workload->edit(inputs[Phase], Phase); !edit)
        {
            return std::unexpected{std::move(edit.error())};
        }

        target.clear();
        workload->draw(target);
        return target.display().and_then([&] { return target.capture(); });
    }

    auto CheckPanel(const fungl::Image& mixed, const fungl::Image& control, std::size_t start) -> void
    {
        constexpr auto width = static_cast<std::size_t>(Size.width);
        std::size_t lit{};

        for (const auto row : std::views::iota(0UZ, static_cast<std::size_t>(Size.height)))
        {
            const auto first = (row * width) + start;
            const auto actual = mixed.pixels().subspan(first, width / 2);
            ASSERT_TRUE(std::ranges::equal(actual, control.pixels().subspan(first, width / 2))) << row;
            lit += static_cast<std::size_t>(std::ranges::count_if(actual, [](auto p) { return p != fungl::Pixel{}; }));
        }

        EXPECT_GT(lit, paths::PerPanel);
    }

    auto CheckPair(const paths::Frame& frame, std::size_t index) -> void
    {
        constexpr float tolerance = 0.001F;
        constexpr fungl::Point shift{.x = static_cast<float>(Size.width) / 2};
        const auto& [ring, line] = frame[index];
        const auto& right = frame[index + paths::PerPanel];
        ASSERT_GT(ring.radius, ring.width);
        EXPECT_GT(fungl::Distance(ring.start, line.start), ring.radius);
        EXPECT_NEAR(fungl::Distance(ring.start + shift, right.front().start), 0, tolerance);
        EXPECT_EQ(ring.radius, right.front().radius);
        EXPECT_NEAR(fungl::Distance(line.start + shift, right.back().start), 0, tolerance);
        EXPECT_NEAR(fungl::Distance(line.end + shift, right.back().end), 0, tolerance);
    }
}

UNIT_TEST(PathBenchmark, PairsTheSameRingsAndHeadingsAcrossBothPanels)
{
    const auto input = paths::MakeInputs(Size, Phase);

    for (const auto index : std::views::iota(0UZ, paths::PerPanel))
    {
        CheckPair(input.changed, index);
    }
}

GPU_TEST(PathBenchmark, MixedFrameMatchesEachControlOnItsOwnHalf)
{
    const auto inputs = Sequence();
    auto target = fungl::RenderTexture::create(Size);
    ASSERT_TRUE(target) << target.error().message;
    const auto analytic = Capture(*target, inputs, {.left = Method::Analytic, .right = Method::Analytic, .update = Update::Rebuild});
    const auto mesh = Capture(*target, inputs, {.left = Method::Mesh, .right = Method::Mesh, .update = Update::Rebuild});
    const auto mixed = Capture(*target, inputs, {.left = Method::Analytic, .right = Method::Mesh, .update = Update::Rebuild});
    ASSERT_TRUE(analytic) << analytic.error().message;
    ASSERT_TRUE(mesh) << mesh.error().message;
    ASSERT_TRUE(mixed) << mixed.error().message;
    EXPECT_FALSE(std::ranges::equal(analytic->pixels(), mesh->pixels()));
    CheckPanel(*mixed, *analytic, 0);
    CheckPanel(*mixed, *mesh, Size.width / 2);
}

GPU_TEST(PathBenchmark, PreparedPathsMatchRebuildAndSparseEditsKeepTheirNeighbors)
{
    auto inputs = Sequence();
    auto target = fungl::RenderTexture::create(Size);
    ASSERT_TRUE(target) << target.error().message;
    const auto capture = [&](Update update) { return Capture(*target, inputs, {.left = Method::Stroke, .right = Method::Fill, .update = update}); };
    const auto rebuilt = capture(Update::Rebuild);
    const auto prepared = capture(Update::Prepared);
    const auto sparse = capture(Update::Sparse);
    ASSERT_TRUE(rebuilt) << rebuilt.error().message;
    ASSERT_TRUE(prepared) << prepared.error().message;
    ASSERT_TRUE(sparse) << sparse.error().message;
    EXPECT_TRUE(std::ranges::equal(prepared->pixels(), rebuilt->pixels()));
    EXPECT_FALSE(std::ranges::equal(sparse->pixels(), rebuilt->pixels()));

    // Rebuild the expected sparse frame independently with only the first
    // contact on each side advanced from the initial phase.
    auto expected = inputs.front().changed;
    expected.front() = inputs[Phase].changed.front();
    expected[paths::PerPanel] = inputs[Phase].changed[paths::PerPanel];
    inputs[Phase].changed = expected;
    const auto reference = capture(Update::Rebuild);
    ASSERT_TRUE(reference) << reference.error().message;
    EXPECT_TRUE(std::ranges::equal(sparse->pixels(), reference->pixels()));
}

GPU_TEST(PathBenchmark, TransformAndRepositionMoveTheSameGeometry)
{
    const auto inputs = Sequence();
    auto target = fungl::RenderTexture::create(Size);
    ASSERT_TRUE(target) << target.error().message;
    const auto capture = [&](Update update) { return Capture(*target, inputs, {.left = Method::Analytic, .right = Method::Mesh, .update = update}); };
    const auto initial = capture(Update::Replay);
    const auto moved = capture(Update::Transform);
    const auto rebuilt = capture(Update::Reposition);
    ASSERT_TRUE(initial && moved && rebuilt);
    EXPECT_FALSE(std::ranges::equal(initial->pixels(), moved->pixels()));

    // Translating the final vertices and translating the center before
    // tessellation round slightly differently at subpixel edges.
    const auto comparison = aa::Compare(*initial, *initial, *moved, *rebuilt);
    ASSERT_TRUE(comparison) << comparison.error().message;
    EXPECT_LT(comparison->motionRms, 1);
}
