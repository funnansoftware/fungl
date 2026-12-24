#include "Test.h"

import std;
import fungl;

#include "support/AllocationFailure.h"
#include "support/Effect.h"

GPU_TEST(ShaderAllocation, BindingKeepsTheProgramValidatedBeforeAllocation)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto shader = test::CreateEffect(*window, true);
    const auto replacement = test::CreateEffect(*window);
    ASSERT_TRUE(shader && replacement);
    constexpr std::array tint{1.0F, 0.0F, 0.0F, 1.0F};
    const auto parameters = std::as_bytes(std::span{tint});
    const auto original = shader->bind(parameters);
    ASSERT_TRUE(original);

    // Replace the handle during the first allocation in bind(). The new
    // shader also accepts sprites, which makes the two programs distinguishable.
    std::expected<fungl::ShaderBinding, fungl::Error> captured;
    const auto bind = [&] { captured = shader->bind(parameters); };
    ASSERT_FALSE(test::ThrowsBadAlloc(bind, 1, [&] { *shader = *replacement; }));
    ASSERT_TRUE(captured) << captured.error().message;
    EXPECT_EQ(*captured, *original);
    EXPECT_FALSE(captured->supports(fungl::ShaderInput::Sprite));
    const auto next = shader->bind(parameters);
    ASSERT_TRUE(next) << next.error().message;
    EXPECT_TRUE(next->supports(fungl::ShaderInput::Sprite));
}
