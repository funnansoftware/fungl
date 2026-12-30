#include "Test.h"

import std;
import fungl;

#include "support/TestFont.h"
#include "support/WindowTestAccess.h"

namespace
{
    constexpr float PointSize = 32;
    constexpr float RowHeight = 4;
    // A busy display, with more labels than a window keeps spare textures without need.
    constexpr auto LabelCount = 150UZ;
    // Both words have the same size.
    constexpr std::array Words{"AB", "BA"};

    // Give every label the other word in every frame.
    auto Draw(fungl::Window& window, std::span<fungl::Text> labels, std::size_t frame) -> void
    {
        window.clear();

        for (auto&& [label, i] : std::views::zip(labels, std::views::iota(0UZ)))
        {
            label.text = Words[(frame + i) % std::size(Words)];
            label.position = {.y = static_cast<float>(i) * RowHeight};
            window.draw(label);
        }

        const auto displayed = window.display();
        ASSERT_TRUE(displayed) << displayed.error().message;
    }

    // Draw all labels in one frame. The third one is in a list, which uploads its text apart from the others.
    [[nodiscard]] auto Capture(fungl::RenderTexture& target, std::span<const fungl::Text> labels) -> std::expected<fungl::Image, fungl::Error>
    {
        for (auto&& [label, i] : std::views::zip(labels, std::views::iota(0)))
        {
            if (i == 2)
            {
                fungl::RenderList list;
                std::ignore = list.add(label);
                target.draw(list);
            }
            else
            {
                target.draw(label);
            }
        }

        return target.display().and_then([&target] { return target.capture(); });
    }

    auto ExpectWrappedLines(const fungl::Text& wrapped, const std::array<fungl::Text, 2>& lines) -> void
    {
        constexpr fungl::Size canvas{.width = 96, .height = 96};
        auto target = fungl::RenderTexture::create(canvas);
        ASSERT_TRUE(target) << target.error().message;
        const auto actual = Capture(*target, std::span{&wrapped, 1});
        ASSERT_TRUE(actual) << actual.error().message;
        target->clear();
        const auto expected = Capture(*target, lines);
        ASSERT_TRUE(expected) << expected.error().message;
        ASSERT_EQ(actual->size(), expected->size());
        ASSERT_TRUE(std::ranges::any_of(expected->pixels(), [](fungl::Pixel pixel) { return pixel.r != 0; }));
        EXPECT_TRUE(std::ranges::equal(actual->pixels(), expected->pixels()));
    }
}

GPU_TEST(TextRendering, CentersScaledBitmapWordsIncludingTheTrailingSpace)
{
    constexpr fungl::Point origin{.x = 4, .y = 6};
    constexpr int width = 24;
    fungl::Text label;
    label.position = origin;
    label.scale = 2;
    label.text = "AB CD";
    ASSERT_TRUE(label.prepare());
    label.layoutOptions = {.width = width, .wrap = fungl::TextWrap::Word, .alignment = fungl::TextAlignment::Center};

    // The rows measure 17 and 11 pixels. Round the offsets down before applying the scale.
    constexpr fungl::Point first{.x = 10, .y = 6};
    constexpr fungl::Point second{.x = 16, .y = 22};
    std::array<fungl::Text, 2> lines{};
    lines[0].text = "AB ";
    lines[0].position = first;
    lines[0].scale = label.scale;
    lines[1].text = "CD";
    lines[1].position = second;
    lines[1].scale = label.scale;
    ExpectWrappedLines(label, lines);
}

GPU_TEST(TextRendering, RealignsPreparedFontLinesWithoutChangingTheText)
{
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    constexpr fungl::Point origin{.x = 4, .y = 6};
    constexpr int width = 56;
    fungl::Text label{*font};
    label.position = origin;
    label.text = "ABT";
    label.layoutOptions = {.width = width, .wrap = fungl::TextWrap::Character};
    ASSERT_TRUE(label.prepare());
    label.layoutOptions.alignment = fungl::TextAlignment::Right;

    // The test font advances 24 pixels per glyph and 32 per line.
    constexpr fungl::Point first{.x = 12, .y = 6};
    constexpr fungl::Point second{.x = 36, .y = 38};
    std::array lines{fungl::Text{*font}, fungl::Text{*font}};
    lines[0].text = "AB";
    lines[0].position = first;
    lines[1].text = "T";
    lines[1].position = second;
    ExpectWrappedLines(label, lines);
}

GPU_TEST(TextRendering, LabelsThatChangeEveryFrameReuseTheirTextures)
{
    auto window = fungl::Window::create();
    auto fresh = fungl::Window::create();
    ASSERT_TRUE(window && fresh);
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    std::vector labels(LabelCount, fungl::Text{*font});
    ASSERT_NO_FATAL_FAILURE(Draw(*window, labels, 0));
    EXPECT_EQ(test::LastRenderStats(*window).textTextures, LabelCount);
    const auto staging = test::StagingBytes(*window);
    constexpr auto lastFrame = 9UZ;

    for (const auto frame : std::views::iota(1UZ, lastFrame + 1))
    {
        SCOPED_TRACE(frame);
        ASSERT_NO_FATAL_FAILURE(Draw(*window, labels, frame));
        EXPECT_EQ(test::LastRenderStats(*window).textTextures, 0U);
        EXPECT_EQ(test::StagingBytes(*window), staging);
    }

    // Reused textures must show the same text as new ones.
    const auto reused = test::CaptureFrame(*window);
    ASSERT_TRUE(reused) << reused.error().message;
    ASSERT_NO_FATAL_FAILURE(Draw(*fresh, labels, lastFrame));
    const auto expected = test::CaptureFrame(*fresh);
    ASSERT_TRUE(expected) << expected.error().message;
    EXPECT_TRUE(std::ranges::equal(reused->pixels(), expected->pixels()));

    if (HasFailure())
    {
        const auto saved = reused->savePng("text-reused.png");
        EXPECT_TRUE(saved) << saved.error().message;
    }
}

GPU_TEST(TextRendering, EveryLabelShowsItsOwnText)
{
    // Labels of one size could show each other's text without a visible sign of damage.
    constexpr std::array words{"AB", "BA", "TH", "HT"};
    constexpr fungl::Size row{.width = 64, .height = 64};
    constexpr fungl::Size view{.width = row.width, .height = row.height * static_cast<int>(std::size(words))};
    auto target = fungl::RenderTexture::create(view);
    ASSERT_TRUE(target) << target.error().message;

    // The second frame has larger text, which does not fit into the textures of the first one.
    for (const auto pointSize : {PointSize / 2, PointSize})
    {
        const auto font = fungl::Font::create(test::FontData(), pointSize);
        ASSERT_TRUE(font) << font.error().message;
        std::vector labels(std::size(words), fungl::Text{*font});

        for (auto&& [label, word, i] : std::views::zip(labels, words, std::views::iota(0)))
        {
            label.text = word;
            label.position = {.y = static_cast<float>(i * row.height)};
        }

        const auto together = Capture(*target, labels);
        ASSERT_TRUE(together) << together.error().message;

        for (auto&& [label, i] : std::views::zip(labels, std::views::iota(0UZ)))
        {
            SCOPED_TRACE(std::format("{} at {} points", label.text, pointSize));
            auto single = fungl::RenderTexture::create(view);
            ASSERT_TRUE(single) << single.error().message;
            const auto alone = Capture(*single, std::span{&label, 1});
            ASSERT_TRUE(alone) << alone.error().message;
            constexpr auto pixels = static_cast<std::size_t>(row.width) * row.height;
            const auto expected = alone->pixels().subspan(i * pixels, pixels);
            EXPECT_TRUE(std::ranges::any_of(expected, [](fungl::Pixel pixel) { return pixel.r != 0; }));
            EXPECT_TRUE(std::ranges::equal(together->pixels().subspan(i * pixels, pixels), expected));
        }
    }
}

GPU_TEST(TextRendering, LabelsThatDisappearReleaseMostOfTheirTextures)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    const auto show = [&](std::size_t count)
    {
        std::vector labels(count, fungl::Text{*font});
        Draw(*window, labels, 0);
    };

    // One frame without text can be a short gap. The next one releases the textures.
    for (const auto count : {LabelCount, 0UZ, 0UZ, LabelCount})
    {
        ASSERT_NO_FATAL_FAILURE(show(count));
    }

    EXPECT_GT(test::LastRenderStats(*window).textTextures, LabelCount / 2);
}

GPU_TEST(TextRendering, ShortTextDoesNotUseTheLargeStagingBuffer)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(font) << font.error().message;
    fungl::Text text{*font};

    // The label shares no line with the page. A line that stays keeps its picture and needs no upload.
    for (const auto* content : {"A\nB\nA\nB\nA\nB\nA\nB", "TH"})
    {
        text.text = content;
        window->draw(text);
        const auto displayed = window->display();
        ASSERT_TRUE(displayed) << displayed.error().message;
    }

    const auto [large, little] = test::StagingBytes(*window);
    EXPECT_GT(little, 0U);
    EXPECT_LT(little, large / 4);
}
