#include "Test.h"

#include "../example/fallingsand/Brush.h"
#include "../example/fallingsand/Sand.h"

namespace
{
    using namespace std::chrono_literals;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    constexpr fungl::Pixel Empty{.a = 0};
    // In a single column the first grain always lands on the requested cell.
    constexpr fungl::Rectangle Field{.size = {.width = 1, .height = 32}};
    constexpr fungl::Point Bottom{.y = static_cast<float>(Field.size.height - 1)};
}

UNIT_TEST(Brush, SavesEachTapUntilTheFirstCatchUpStep)
{
    auto image = fungl::Image::create(Field.size, Empty);
    ASSERT_TRUE(image);
    Sand sand{std::move(*image)};
    Brush brush;
    constexpr int rate = 144;
    constexpr int maxSteps = 8;
    fungl::FixedStepClock clock{rate, maxSteps};

    brush.handle(Mouse{.type = Mouse::Type::ButtonPressed, .button = Mouse::Button::Left});
    brush.handle(Mouse{.type = Mouse::Type::ButtonReleased, .button = Mouse::Button::Left});
    EXPECT_EQ(clock.advance(3ms).steps, 0);
    brush.handle(Touch{.type = Touch::Type::Pressed, .position = Bottom});
    brush.handle(Touch{.type = Touch::Type::Released, .position = Bottom});
    ASSERT_EQ(clock.advance(11ms).steps, 2);

    brush.apply(sand, Field);
    EXPECT_NE(sand.image().pixels().front(), Empty);
    EXPECT_NE(sand.image().pixels().back(), Empty);
    sand.clear();
    brush.apply(sand, Field);
    EXPECT_TRUE(std::ranges::all_of(sand.image().pixels(), [](auto pixel) { return pixel == Empty; }));
}

UNIT_TEST(Brush, RepeatsHeldInputUntilReleaseAndDiscardsCanceledInput)
{
    auto image = fungl::Image::create(Field.size, Empty);
    ASSERT_TRUE(image);
    Sand sand{std::move(*image)};
    Brush brush;
    brush.handle(Touch{.type = Touch::Type::Pressed});
    brush.apply(sand, Field);
    EXPECT_NE(sand.image().pixels().front(), Empty);
    sand.clear();
    brush.apply(sand, Field);
    EXPECT_NE(sand.image().pixels().front(), Empty);
    brush.handle(Touch{.type = Touch::Type::Released});
    sand.clear();
    brush.handle(Touch{.type = Touch::Type::Pressed});
    brush.handle(Touch{.type = Touch::Type::Canceled});
    brush.apply(sand, Field);
    EXPECT_EQ(sand.image().pixels().front(), Empty);
}

UNIT_TEST(Brush, PreservesEraserDragAndFollowingPourInOrder)
{
    auto image = fungl::Image::create(Field.size);
    ASSERT_TRUE(image);
    Sand sand{std::move(*image)};
    Brush brush;
    brush.handle(Mouse{.type = Mouse::Type::ButtonPressed, .button = Mouse::Button::Right});
    brush.handle(Mouse{.type = Mouse::Type::ButtonReleased, .position = Bottom, .button = Mouse::Button::Right});
    brush.handle(Mouse{.type = Mouse::Type::ButtonPressed, .position = Bottom, .button = Mouse::Button::Left});
    brush.apply(sand, Field);
    EXPECT_EQ(sand.image().pixels().front(), Empty);
    EXPECT_EQ(sand.image().pixels()[Field.size.height / 2], Empty);
    EXPECT_NE(sand.image().pixels().back(), Empty);
}
