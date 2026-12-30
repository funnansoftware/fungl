#include "Test.h"

import std;
import fungl;

#include "support/AllocationFailure.h"

namespace
{
    constexpr fungl::Size Extent{.width = 64, .height = 32};
    constexpr fungl::Rectangle Box{.position = {.x = 8, .y = 16}, .size = {.width = 24, .height = 8}};

    auto Draw(fungl::RenderTexture& target) -> void
    {
        fungl::RenderList boxes;
        std::ignore = boxes.add(Box);
        fungl::Text label;
        label.text = "fungl";
        target.clear({.b = 1});
        target.draw(boxes);
        target.draw(label);
    }

    [[nodiscard]] auto Show(fungl::RenderTexture& target) -> std::expected<fungl::Image, fungl::Error>
    {
        Draw(target);
        return target.display().and_then([&target] { return target.capture(); });
    }

    class RenderTextureAllocation : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            // display() swaps frames in noexcept code.
            if (test::NewContainersAllocate())
            {
                GTEST_SKIP() << "Containers allocate in noexcept constructors";
            }
        }
    };
}

GPU_TEST_F(RenderTextureAllocation, TheNextFrameIsCompleteAfterDisplayRunsOutOfMemory)
{
    auto reference = fungl::RenderTexture::create(Extent);
    ASSERT_TRUE(reference) << reference.error().message;
    const auto expected = Show(*reference);
    ASSERT_TRUE(expected) << expected.error().message;

    // Every new target uploads its geometry and text again. Fail its first allocation, then its second and so on.
    bool failed = true;
    auto failAt = 0UZ;

    while (failed)
    {
        SCOPED_TRACE(std::format("allocation {}", ++failAt));
        auto target = fungl::RenderTexture::create(Extent);
        ASSERT_TRUE(target) << target.error().message;
        Draw(*target);
        failed = test::ThrowsBadAlloc([&target] { std::ignore = target->display(); }, failAt);
        const auto next = Show(*target);
        ASSERT_TRUE(next) << next.error().message;
        ASSERT_TRUE(std::ranges::equal(next->pixels(), expected->pixels()));
    }

    // The last target made every allocation that it needed.
    EXPECT_GT(failAt, 1U);
}
