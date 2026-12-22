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

    struct InspectedCircle : fungl::Circle
    {
        mutable int calls{};

        // Deliberately hide Circle::draw to verify exact-type capture.
        // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
        auto draw(fungl::DrawList& list) const -> void
        {
            ++calls;
            EXPECT_TRUE(std::empty(list.triangles()));
            fungl::Circle::draw(list);
            EXPECT_FALSE(std::empty(list.triangles()));
            list.clear();
            list.draw(Box);
            EXPECT_EQ(std::size(list.triangles()), 2U);
        }
    };

    auto RelocateEntry(fungl::RenderList& items, fungl::RenderId first, fungl::RenderId target, std::span<fungl::RenderId> added) -> void
    {
        ASSERT_TRUE(items.remove(first));

        for (auto& id : added)
        {
            id = items.add(Box);
        }

        ASSERT_TRUE(items.moveBefore(target, std::nullopt));
    }

    auto ExpectError(const std::expected<void, fungl::Error>& result, fungl::ErrorCode code) -> void
    {
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, code);
        EXPECT_FALSE(std::empty(result.error().message));
    }

    auto ExpectInvalidId(const std::expected<void, fungl::Error>& result) -> void
    {
        ExpectError(result, fungl::ErrorCode::InvalidRenderId);
    }

    [[nodiscard]] auto ReuseMovedFromList(fungl::RenderList& items, fungl::RenderId original) -> fungl::RenderId
    {
        EXPECT_TRUE(std::empty(items));
        // The public contract permits adding to the moved-from list without resetting it first.
        const auto replacement = items.add(Box); // NOLINT(clang-analyzer-cplusplus.Move)
        EXPECT_NE(replacement, original);
        EXPECT_FALSE(items.contains(original));
        EXPECT_TRUE(items.contains(replacement));
        return replacement;
    }

    struct CapturedEntries
    {
        fungl::RenderId empty;
        fungl::RenderId composite;
    };

    auto HideTransformedEntry(fungl::RenderList& items, CapturedEntries entries) -> void
    {
        ASSERT_TRUE(items.setTransform(entries.composite, {.tx = 10}));
        ASSERT_TRUE(items.setVisible(entries.composite, false));
        EXPECT_EQ(std::size(items), 2U);
        EXPECT_TRUE(items.contains(entries.empty));
        EXPECT_TRUE(items.contains(entries.composite));
    }

    auto SwapEmptyEntryAndShow(fungl::RenderList& items, CapturedEntries entries) -> void
    {
        ASSERT_TRUE(items.update(entries.composite, fungl::Rectangle{}));
        ASSERT_TRUE(items.update(entries.empty, Box));
        ASSERT_TRUE(items.setVisible(entries.composite, true));
        EXPECT_EQ(std::size(items), 2U);
        EXPECT_TRUE(items.contains(entries.empty));
        EXPECT_TRUE(items.contains(entries.composite));
    }

    auto ExpectCaptureFailure(const auto& capture) -> void
    {
        EXPECT_THROW(std::ignore = capture(), std::runtime_error);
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
    const auto newId = ReuseMovedFromList(source, original);
    EXPECT_FALSE(moved.contains(newId));

    source = std::move(moved);
    EXPECT_TRUE(source.contains(original));
    EXPECT_FALSE(source.contains(newId));
    EXPECT_TRUE(source.update(original, Box));
    const auto replacement = ReuseMovedFromList(moved, original);
    EXPECT_FALSE(source.contains(replacement));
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
            ExpectError(items.setTransform(id, invalid), fungl::ErrorCode::InvalidTransform);
        }
    }

    EXPECT_TRUE(items.setTransform(id, {.xx = -1, .tx = 20}));
    EXPECT_TRUE(items.setTransform(id, {}));
}

UNIT_TEST(RenderList, CapturesOnceIntoAnEmptyListAndPreservesHiddenAndEmptyEntries)
{
    fungl::RenderList items;
    std::vector<std::size_t> captures;
    const CustomDrawable composite{[&captures, box = std::make_unique<fungl::Rectangle>(Box)](fungl::DrawList& list)
                                   {
                                       captures.push_back(std::size(list.triangles()));
                                       list.draw(*box);
                                       list.draw(fungl::Circle{.radius = 3});
                                   }};
    static_assert(!std::copy_constructible<decltype(composite)>);
    const CapturedEntries entries{.empty = items.add(fungl::Rectangle{}), .composite = items.add(composite)};
    EXPECT_EQ(captures, (std::vector<std::size_t>{0}));
    HideTransformedEntry(items, entries);
    EXPECT_EQ(captures, (std::vector<std::size_t>{0}));
    ASSERT_TRUE(items.update(entries.composite, composite));
    EXPECT_EQ(captures, (std::vector<std::size_t>{0, 0}));
    SwapEmptyEntryAndShow(items, entries);
    EXPECT_EQ(captures, (std::vector<std::size_t>{0, 0}));
}

UNIT_TEST(RenderList, KeepsNestedUpdatesToTheSameEntryIsolated)
{
    fungl::RenderList items;
    const auto id = items.add(Box);
    ASSERT_TRUE(items.update(id, Box));
    std::vector<std::size_t> counts;
    const CustomDrawable record{[&counts](fungl::DrawList& list) { counts.push_back(std::size(list.triangles())); }};
    const CustomDrawable outer{[&](fungl::DrawList& list)
                               {
                                   list.draw(record);
                                   list.draw(Box);
                                   ASSERT_TRUE(items.update(id, record));
                                   list.draw(record);
                               }};
    ASSERT_TRUE(items.update(id, outer));
    EXPECT_EQ(counts, (std::vector<std::size_t>{0, 0, 2}));
}

UNIT_TEST(RenderList, CapturesDerivedShapesWithAnOrdinaryDrawList)
{
    fungl::RenderList items;
    constexpr fungl::Circle circle{.radius = 5};
    const InspectedCircle inspected{circle};
    const auto id = items.add(inspected);
    EXPECT_EQ(inspected.calls, 1);
    ASSERT_TRUE(items.update(id, circle));
    ASSERT_TRUE(items.update(id, inspected));
    EXPECT_EQ(inspected.calls, 2);
}

UNIT_TEST(RenderList, KeepsTheSameEntryAcrossCircleDetailChangesAndFallbacks)
{
    fungl::RenderList items;
    constexpr fungl::Circle small{.radius = 3};
    const auto id = items.add(small);

    // Reuse the 12-segment directions, cross the next detail threshold and reach the segment limit.
    constexpr std::array updates{
        fungl::Circle{.center = {.x = -2.5F, .y = 8}, .radius = 9},
        fungl::Circle{.radius = 9.5F},
        fungl::Circle{.radius = 1'000'000},
        fungl::Circle{.radius = std::numeric_limits<float>::quiet_NaN()},
        fungl::Circle{.radius = std::numeric_limits<float>::denorm_min()},
        fungl::Circle{.radius = 9, .outline = {.thickness = 1}},
        small,
    };

    for (const auto& circle : updates)
    {
        ASSERT_TRUE(items.update(id, circle)) << circle.radius;
        EXPECT_EQ(std::size(items), 1U);
    }

    // The outlined circle's recycled DrawList must be empty for the next callback.
    const InspectedCircle inspected{small};
    ASSERT_TRUE(items.update(id, inspected));
    EXPECT_EQ(inspected.calls, 1);
}

UNIT_TEST(RenderList, CommitsAfterANestedRemovalAndGrowthRelocateTheTarget)
{
    fungl::RenderList items;
    const auto first = items.add(Box);
    const auto target = items.add(Box);
    constexpr std::size_t count = 64;
    std::array<fungl::RenderId, count> added{};
    const CustomDrawable relocate{[&](fungl::DrawList& list)
                                  {
                                      RelocateEntry(items, first, target, added);
                                      constexpr fungl::Circle circle{.radius = 5};
                                      list.draw(circle);
                                  }};
    ASSERT_TRUE(items.update(target, relocate));
    EXPECT_FALSE(items.contains(first));
    ASSERT_TRUE(items.remove(target));
    EXPECT_EQ(std::size(items), count);

    for (const auto id : added)
    {
        EXPECT_TRUE(items.contains(id));
    }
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
                                     constexpr fungl::Circle circle{.radius = 5};
                                     list.draw(circle);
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
    bool fail = true;
    const CustomDrawable drawable{[&](fungl::DrawList& list)
                                  {
                                      EXPECT_TRUE(std::empty(list.triangles()));
                                      list.draw(Box);

                                      if (fail)
                                      {
                                          throw std::runtime_error{"failed during capture"};
                                      }
                                  }};
    ExpectCaptureFailure([&] { return items.add(drawable); });
    ASSERT_TRUE(items.update(id, Box));
    ExpectCaptureFailure([&] { return items.update(id, drawable); });
    EXPECT_EQ(std::size(items), 1U);
    EXPECT_TRUE(items.contains(id));
    fail = false;
    EXPECT_TRUE(items.update(id, drawable));
}

UNIT_TEST(RenderList, RejectsATextFailureInsideACompositeUpdateAndAllowsRetry)
{
    fungl::RenderList items;
    const auto id = items.add(Box);
    fungl::Text label;
    label.text.assign("A\0B", 3);
    const CustomDrawable composite{[&label](fungl::DrawList& list)
                                   {
                                       list.draw(Box);
                                       list.draw(label);
                                   }};

    ExpectError(items.update(id, composite), fungl::ErrorCode::TextRenderingFailed);
    EXPECT_TRUE(items.contains(id));
    label.text = "fixed";
    EXPECT_TRUE(items.update(id, composite));
}
