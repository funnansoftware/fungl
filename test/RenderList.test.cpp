#include "Test.h"

import std;
import fungl;

namespace
{
    static_assert(std::copyable<fungl::RenderId>);
    static_assert(std::equality_comparable<fungl::RenderId>);
    static_assert(!std::is_copy_constructible_v<fungl::RenderList>);
    static_assert(!std::is_copy_assignable_v<fungl::RenderList>);
    static_assert(std::is_nothrow_move_constructible_v<fungl::RenderList>);
    static_assert(std::is_nothrow_move_assignable_v<fungl::RenderList>);
    static_assert(!fungl::Drawable<fungl::RenderList>);

    template <typename F>
    struct CustomDrawable
    {
        F draw;
    };

    constexpr fungl::Rectangle Box{.size = {.width = 20, .height = 10}};

    auto ExpectInvalidId(const std::expected<void, fungl::Error>& result) -> void
    {
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidRenderId);
        EXPECT_FALSE(std::empty(result.error().message));
    }
}

UNIT_TEST(RenderList, KeepsIdsAcrossGrowthAndReorderingButNeverRevivesRemovedEntries)
{
    fungl::RenderList items;
    EXPECT_TRUE(std::empty(items));
    const auto first = items.add(Box);
    constexpr std::size_t extraCount = 1024;
    std::array<fungl::RenderId, extraCount> ids{};

    for (auto& id : ids)
    {
        id = items.add(Box);
    }

    ASSERT_TRUE(items.moveBefore(ids.back(), first));
    ASSERT_TRUE(items.moveBefore(first, first));
    ASSERT_TRUE(items.moveBefore(first, std::nullopt));
    ASSERT_TRUE(items.remove(first));
    const auto replacement = items.add(Box);
    EXPECT_NE(first, replacement);
    EXPECT_FALSE(items.contains(first));
    EXPECT_TRUE(items.contains(replacement));
    EXPECT_EQ(std::size(items), extraCount + 1);

    for (const auto id : ids)
    {
        EXPECT_TRUE(items.contains(id));
    }

    items.clear();
    EXPECT_TRUE(std::empty(items));
    const auto fresh = items.add(Box);
    EXPECT_TRUE(items.contains(fresh));
    EXPECT_FALSE(items.contains(first));
    EXPECT_FALSE(items.contains(replacement));
    EXPECT_FALSE(items.contains(ids.front()));
}

UNIT_TEST(RenderList, MovesTransferMembershipAndLeaveTheSourceReusable)
{
    fungl::RenderList source;
    const auto original = source.add(Box);
    auto moved = std::move(source);
    EXPECT_TRUE(moved.contains(original));
    EXPECT_TRUE(std::empty(source)); // NOLINT(bugprone-use-after-move)
    const auto newId = source.add(Box);
    EXPECT_FALSE(source.contains(original));
    EXPECT_FALSE(moved.contains(newId));

    source = std::move(moved);
    EXPECT_TRUE(std::empty(moved)); // NOLINT(bugprone-use-after-move)
    EXPECT_TRUE(source.contains(original));
    EXPECT_FALSE(source.contains(newId));
    EXPECT_TRUE(source.update(original, Box));
    EXPECT_NE(moved.add(Box), original);
}

UNIT_TEST(RenderList, RejectsDefaultStaleAndForeignIdsBeforeCallingUserCode)
{
    fungl::RenderList items;
    fungl::RenderList other;
    const auto foreign = other.add(Box);
    const auto stale = items.add(Box);
    ASSERT_TRUE(items.remove(stale));
    const auto valid = items.add(Box);
    const CustomDrawable unexpected{[](fungl::DrawList&) { ADD_FAILURE() << "Invalid update invoked the drawable"; }};

    for (const auto invalid : {fungl::RenderId{}, stale, foreign})
    {
        EXPECT_FALSE(items.contains(invalid));
        ExpectInvalidId(items.update(invalid, unexpected));
        ExpectInvalidId(items.setVisible(invalid, false));
        ExpectInvalidId(items.setTransform(invalid, {}));
        ExpectInvalidId(items.moveBefore(invalid, valid));
        ExpectInvalidId(items.moveBefore(valid, invalid));
        ExpectInvalidId(items.remove(invalid));
    }

    EXPECT_EQ(std::size(items), 1U);
    EXPECT_TRUE(items.contains(valid));
    EXPECT_TRUE(other.contains(foreign));
}

UNIT_TEST(RenderList, RejectsNonfiniteTransformsAndAcceptsIdentityAndReflections)
{
    fungl::RenderList items;
    const auto id = items.add(Box);
    using Matrix = fungl::Transform2D;

    for (const auto field : {&Matrix::xx, &Matrix::xy, &Matrix::yx, &Matrix::yy, &Matrix::tx, &Matrix::ty})
    {
        for (const float value : {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
        {
            Matrix invalid;
            invalid.*field = value;
            const auto result = items.setTransform(id, invalid);
            ASSERT_FALSE(result);
            EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidTransform);
            EXPECT_FALSE(std::empty(result.error().message));
        }
    }

    EXPECT_TRUE(items.setTransform(id, {.xx = -1, .tx = 20}));
    EXPECT_TRUE(items.setTransform(id, {}));
}

UNIT_TEST(RenderList, CapturesOnceIntoAnEmptyListAndPreservesHiddenAndEmptyEntries)
{
    fungl::RenderList items;
    const auto empty = items.add(fungl::Rectangle{});
    int captures{};
    const CustomDrawable composite{[&captures, box = std::make_unique<fungl::Rectangle>(Box)](fungl::DrawList& list)
                                   {
                                       ++captures;
                                       EXPECT_TRUE(std::empty(list.triangles()));
                                       list.draw(*box);
                                       list.draw(fungl::Circle{.radius = 3});
                                   }};
    static_assert(!std::copy_constructible<decltype(composite)>);
    const auto id = items.add(composite);
    EXPECT_EQ(captures, 1);
    ASSERT_TRUE(items.setTransform(id, {.tx = 10}));
    ASSERT_TRUE(items.setVisible(id, false));
    EXPECT_EQ(captures, 1);
    EXPECT_EQ(std::size(items), 2U);
    EXPECT_TRUE(items.contains(empty));
    EXPECT_TRUE(items.contains(id));
    ASSERT_TRUE(items.update(id, composite));
    EXPECT_EQ(captures, 2);
    ASSERT_TRUE(items.update(id, fungl::Rectangle{}));
    ASSERT_TRUE(items.update(empty, Box));
    ASSERT_TRUE(items.setVisible(id, true));
    EXPECT_EQ(std::size(items), 2U);
    EXPECT_EQ(captures, 2);
}

UNIT_TEST(RenderList, RechecksTheIdWhenADrawableReplacesItsOwnEntry)
{
    fungl::RenderList items;
    const auto original = items.add(Box);
    fungl::RenderId replacement;
    const CustomDrawable replace{[&](fungl::DrawList& list)
                                 {
                                     ASSERT_TRUE(items.remove(original));
                                     replacement = items.add(Box);
                                     list.draw(fungl::Circle{.radius = 5});
                                 }};
    ExpectInvalidId(items.update(original, replace));
    EXPECT_FALSE(items.contains(original));
    EXPECT_TRUE(items.contains(replacement));
    EXPECT_EQ(std::size(items), 1U);
}

UNIT_TEST(RenderList, DiscardsPartialCapturesAfterDrawableExceptions)
{
    fungl::RenderList items;
    const auto id = items.add(Box);
    const CustomDrawable failed{[](fungl::DrawList& list)
                                {
                                    list.draw(Box);
                                    throw std::runtime_error{"failed during capture"};
                                }};
    EXPECT_THROW(static_cast<void>(items.add(failed)), std::runtime_error);
    EXPECT_THROW(static_cast<void>(items.update(id, failed)), std::runtime_error);
    EXPECT_EQ(std::size(items), 1U);
    EXPECT_TRUE(items.contains(id));
    EXPECT_TRUE(items.update(id, Box));
}
