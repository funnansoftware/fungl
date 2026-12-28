#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"
#include "support/RecordCount.h"

namespace
{
    using RenderState = test::InputWindow;
    constexpr fungl::Vertex Origin{.x = 2, .y = 3, .color = {.g = 0.25F}, .texCoord = {.x = 11, .y = 42}};
    constexpr fungl::Triangle Shape{Origin, fungl::Vertex{.x = 10, .y = 3}, fungl::Vertex{.x = 2, .y = 10}};
    constexpr fungl::RenderState Pose{.transform = {.xx = 2, .xy = -1, .yx = 3, .yy = 4, .tx = 17, .ty = 5}};
    constexpr fungl::RenderState Invalid{.transform = {.ty = std::numeric_limits<float>::quiet_NaN()}};
    constexpr fungl::Point LocalOrigin{.x = Origin.x, .y = Origin.y};
    constexpr fungl::Point PosedOrigin{.x = 18, .y = 23};

    template <std::invocable<fungl::DrawList&> F>
    struct Callback
    {
        F draw;
    };

    struct Source
    {
        fungl::RenderList items;
        mutable int reads{};

        [[nodiscard]] auto renderList() const noexcept -> const fungl::RenderList&
        {
            ++reads;
            return items;
        }
    };

    struct ClearSegment : Source
    {
        static auto draw(fungl::DrawList& list) -> void
        {
            list.clear();
        }
    };

    static_assert(fungl::RenderListSource<Source>);
    static_assert(fungl::Drawable<ClearSegment> && !fungl::RenderListSource<ClearSegment>);
    static_assert(std::is_aggregate_v<fungl::RenderState>);
    static_assert(!fungl::RenderState{}.blend);

    auto ExpectOrigin(const fungl::DrawList& list, std::size_t index, fungl::Point expected) -> void
    {
        const auto triangles = list.triangles();
        ASSERT_LT(index, std::size(triangles));
        const auto& vertex = triangles[index].front();
        EXPECT_EQ(vertex.x, expected.x);
        EXPECT_EQ(vertex.y, expected.y);
        EXPECT_EQ(vertex.color, Origin.color);
        EXPECT_EQ(vertex.texCoord, Origin.texCoord);
    }

    auto ExpectFailure(fungl::Window& window, fungl::ErrorCode code) -> void
    {
        const auto failed = window.display();
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, code);
        EXPECT_FALSE(std::empty(failed.error().message));
    }

    auto ExpectThrow(fungl::Window& window, const fungl::RenderState& state) -> void
    {
        const Callback throwing{[](fungl::DrawList&) { throw std::runtime_error{"nested draw"}; }};
        EXPECT_THROW(window.draw(throwing, state), std::runtime_error);
    }

    auto ExpectPosedVertex(const fungl::Vertex& actual, const fungl::Vertex& local) -> void
    {
        EXPECT_EQ(actual.x, (2 * local.x) - local.y + 17);
        EXPECT_EQ(actual.y, (3 * local.x) + (4 * local.y) + 5);
        EXPECT_EQ(actual.color, local.color);
        EXPECT_EQ(actual.texCoord, local.texCoord);
    }
}

UNIT_TEST(RenderState, DefaultsToIdentityAndCopiesByValue)
{
    fungl::RenderState state;
    EXPECT_EQ(state.transform, fungl::Transform2D{});
    const auto copy = state;
    state.transform = Pose.transform;
    EXPECT_EQ(copy.transform, fungl::Transform2D{});
}

GPU_TEST_F(RenderState, ImmediateDrawsShareOneSegmentAndTransformOnlyNewVertices)
{
    auto state = Pose;
    int calls{};
    const Callback composite{[&](fungl::DrawList& list)
                             {
                                 ++calls;
                                 state = Invalid;
                                 ExpectOrigin(list, 0, LocalOrigin);
                                 list.draw(Shape);
                                 ExpectOrigin(list, 1, PosedOrigin);
                                 list.draw(Callback{[](fungl::DrawList& child) { child.draw(Shape); }});
                                 ExpectOrigin(list, 2, PosedOrigin);
                             }};
    window().draw(Shape);
    window().draw(composite, state);
    EXPECT_EQ(calls, 1);
    window().draw(Shape);
    window().draw(Callback{[](fungl::DrawList& list)
                           {
                               ASSERT_EQ(std::size(list.triangles()), 4U);
                               ExpectOrigin(list, 0, LocalOrigin);
                               ExpectOrigin(list, 1, PosedOrigin);
                               ExpectOrigin(list, 2, PosedOrigin);
                               ExpectOrigin(list, 3, LocalOrigin);
                           }});
    ASSERT_TRUE(window().display());
    EXPECT_EQ(calls, 1);
}

GPU_TEST_F(RenderState, NestedWindowDrawsOverrideThenRestoreStateEvenOnThrow)
{
    constexpr fungl::RenderState shift{.transform = {.tx = 41}};
    constexpr fungl::Point shifted{.x = 43, .y = 3};
    constexpr auto afterNested = 5UZ;
    const Callback outer{[&](fungl::DrawList& list)
                         {
                             list.draw(Shape);
                             window().draw(Shape);
                             window().draw(Shape, shift);
                             list.draw(Shape);
                             ExpectThrow(window(), shift);
                             list.draw(Shape);
                             ASSERT_EQ(std::size(list.triangles()), afterNested);
                             ExpectOrigin(list, 0, PosedOrigin);
                             ExpectOrigin(list, 1, LocalOrigin);
                             ExpectOrigin(list, 2, shifted);
                             ExpectOrigin(list, 3, PosedOrigin);
                             ExpectOrigin(list, 4, PosedOrigin);
                         }};
    window().draw(outer, Pose);
    ExpectThrow(window(), Pose);
    window().draw(Shape);
    window().draw(Callback{[&](fungl::DrawList& list) { ExpectOrigin(list, afterNested, LocalOrigin); }});
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderState, CopiesPendingPositionsAndRestoresTheActiveScopeAfterAMove)
{
    const fungl::RenderState shift{.transform = {.tx = 8}};
    constexpr fungl::Point shifted{.x = 10, .y = 3};
    const fungl::RenderState same{.transform = {.xy = -0.0F, .tx = 8}};
    window().draw(Shape, shift);
    window().draw(Shape, same);
    window().draw(Shape, {});
    fungl::DrawList saved;
    window().draw(Callback{[&](fungl::DrawList& list)
                           {
                               saved = list;
                               list.clear();
                               list.draw(Shape);
                               const auto copy = list;
                               auto moved = std::move(list);
                               // Moving the geometry must leave the callback's original list usable.
                               list.clear(); // NOLINT(bugprone-use-after-move)
                               list.draw(Shape);
                               ExpectOrigin(copy, 0, PosedOrigin);
                               ExpectOrigin(moved, 0, PosedOrigin);
                               ExpectOrigin(list, 0, PosedOrigin);
                           }},
                  Pose);
    window().draw(Shape);
    window().draw(Callback{[](fungl::DrawList& list)
                           {
                               ExpectOrigin(list, 0, PosedOrigin);
                               ExpectOrigin(list, 1, LocalOrigin);
                           }});
    ASSERT_TRUE(window().display());
    ASSERT_EQ(std::size(saved.triangles()), 3U);
    ExpectOrigin(saved, 0, shifted);
    ExpectOrigin(saved, 1, shifted);
    ExpectOrigin(saved, 2, LocalOrigin);
}

GPU_TEST_F(RenderState, NestedClearKeepsActiveStateAndDiscardsOnlyTheCurrentSegment)
{
    const ClearSegment reset;
    const Callback composite{[&](fungl::DrawList& list)
                             {
                                 list.draw(Shape);
                                 list.draw(reset);
                                 EXPECT_TRUE(std::empty(list.triangles()));
                                 EXPECT_TRUE(list.status());
                                 list.draw(Shape);
                                 ExpectOrigin(list, 0, PosedOrigin);
                             }};
    window().draw(Shape, Invalid);
    window().draw(composite, Pose);
    ASSERT_TRUE(window().display());

    fungl::Text bad;
    bad.scale = 0;
    window().draw(bad);
    window().draw(fungl::RenderList{}, Pose);
    window().draw(composite, Pose);
    EXPECT_EQ(reset.reads, 0);
    ExpectFailure(window(), fungl::ErrorCode::TextRenderingFailed);
}

GPU_TEST_F(RenderState, RetainedSubmissionInsideACallbackPreservesItsState)
{
    fungl::RenderList items;
    std::ignore = items.add(Shape);
    const Callback outer{[&](fungl::DrawList& list)
                         {
                             list.draw(Shape);
                             ExpectOrigin(list, 0, PosedOrigin);
                             constexpr fungl::RenderState offset{.transform = {.ty = 100}};
                             window().draw(items, offset);
                             EXPECT_TRUE(std::empty(list.triangles()));
                             list.draw(Shape);
                             ExpectOrigin(list, 0, PosedOrigin);
                         }};
    window().draw(outer, Pose);
    window().draw(Shape);
    window().draw(Callback{[&](fungl::DrawList& list) { ExpectOrigin(list, 1, LocalOrigin); }});
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderState, TransformsBitmapQuadsOnceAndPreservesTextureCoordinates)
{
    fungl::Text label;
    label.text = "AB";
    label.position = {.x = 2, .y = 3};
    fungl::DrawList local;
    local.draw(label);
    ASSERT_TRUE(local.status());
    ASSERT_EQ(std::size(local.triangles()), 4U);
    window().draw(label, Pose);
    window().draw(Callback{[&](fungl::DrawList& list)
                           {
                               ASSERT_EQ(std::size(list.triangles()), std::size(local.triangles()));

                               for (auto&& [actual, original] : std::views::zip(list.triangles(), local.triangles()))
                               {
                                   for (auto&& [vertex, point] : std::views::zip(actual, original))
                                   {
                                       ExpectPosedVertex(vertex, point);
                                   }
                               }
                           }});
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderState, RejectsEachNonfiniteCoefficientBeforeInvokingCallbacksAndRecovers)
{
    using T = fungl::Transform2D;
    constexpr std::array fields{&T::xx, &T::xy, &T::yx, &T::yy, &T::tx, &T::ty};
    constexpr float infinity = std::numeric_limits<float>::infinity();
    std::vector<std::size_t> counts;
    const test::RecordCount record{counts};
    const Source source;

    for (const auto field : fields)
    {
        for (const auto value : {infinity, -infinity, std::numeric_limits<float>::quiet_NaN()})
        {
            auto state = Pose;
            state.transform.*field = value;
            window().draw(record, state);
            ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
            window().draw(source.items, state);
            ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
            window().draw(source, state);
            ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
        }
    }

    EXPECT_EQ(source.reads, 0);
    EXPECT_TRUE(std::empty(counts));
    window().draw(record, Pose);
    window().draw(source, Pose);
    ASSERT_TRUE(window().display());
    EXPECT_EQ(source.reads, 1);
    EXPECT_EQ(counts, (std::vector<std::size_t>{0}));
}

GPU_TEST_F(RenderState, RejectsUnknownBlendModesBeforeInvokingCallbacksAndRecovers)
{
    constexpr fungl::RenderState unknown{.blend = std::bit_cast<fungl::BlendMode>(std::uint8_t{7})};
    std::vector<std::size_t> counts;
    const test::RecordCount record{counts};
    const Source source;
    window().draw(record, unknown);
    ExpectFailure(window(), fungl::ErrorCode::InvalidBlendMode);
    window().draw(source.items, unknown);
    ExpectFailure(window(), fungl::ErrorCode::InvalidBlendMode);
    window().draw(source, unknown);
    ExpectFailure(window(), fungl::ErrorCode::InvalidBlendMode);

    // A pushed state is checked by each draw that inherits it.
    window().statePush(unknown);
    window().draw(Shape);
    ExpectFailure(window(), fungl::ErrorCode::InvalidBlendMode);
    window().draw(source.items);
    ExpectFailure(window(), fungl::ErrorCode::InvalidBlendMode);
    window().statePop();

    EXPECT_EQ(source.reads, 0);
    EXPECT_TRUE(std::empty(counts));
    window().draw(record);
    window().draw(source);
    ASSERT_TRUE(window().display());
    EXPECT_EQ(source.reads, 1);
    EXPECT_EQ(counts, (std::vector<std::size_t>{0}));
}

GPU_TEST_F(RenderState, ReportsErrorsInSubmissionOrderAndClearsTheFailedFrame)
{
    fungl::Text bad;
    bad.scale = 0;
    fungl::RenderList items;
    std::ignore = items.add(bad);
    window().draw(bad, Pose);
    window().draw(items, Invalid);
    ExpectFailure(window(), fungl::ErrorCode::TextRenderingFailed);
    window().draw(items, Invalid);
    window().draw(bad, Pose);
    ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
    window().draw(items, Pose);
    window().draw(Shape, Invalid);
    ExpectFailure(window(), fungl::ErrorCode::TextRenderingFailed);
    window().draw(Shape, Invalid);
    window().draw(items, Pose);
    ExpectFailure(window(), fungl::ErrorCode::InvalidTransform);
    window().draw(items, Invalid);
    window().clear();
    window().draw(Shape, Pose);
    EXPECT_TRUE(window().display());
}

GPU_TEST_F(RenderState, SourceCapturesOneRevisionAndClosedWindowsIgnoreEveryOverload)
{
    fungl::Text bad;
    bad.scale = 0;
    Source source;
    const auto id = source.items.add(bad);
    auto state = Pose;
    window().draw(source, state);
    ASSERT_EQ(source.reads, 1);
    state = Invalid;
    ASSERT_TRUE(source.items.update(id, Shape));
    ExpectFailure(window(), fungl::ErrorCode::TextRenderingFailed);
    window().draw(source, Pose);
    ASSERT_EQ(source.reads, 2);
    ASSERT_TRUE(source.items.update(id, fungl::Text{}));
    ASSERT_TRUE(window().display());
    window().close();
    std::vector<std::size_t> counts;

    for (const auto& value : {Pose, Invalid})
    {
        window().draw(test::RecordCount{counts}, value);
        window().draw(source, value);
        window().draw(source.items, value);
    }

    EXPECT_EQ(source.reads, 2);
    EXPECT_TRUE(std::empty(counts));
    EXPECT_TRUE(window().display());
}
