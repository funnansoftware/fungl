#include "Artwork.h"

namespace
{
    constexpr fungl::Size Card{.width = 320, .height = 232};
    constexpr fungl::Size Sticker{.width = 2 * SceneEditor::Radius, .height = 2 * SceneEditor::Radius};
    constexpr fungl::Color Paper{.r = 1, .g = 0.98F, .b = 0.91F};
    constexpr fungl::Color Ink{.r = 0.12F, .g = 0.12F, .b = 0.22F};
    constexpr fungl::Color Gold{.r = 1, .g = 0.78F, .b = 0.24F};

    auto Mountains(fungl::RenderTexture& art) -> void
    {
        constexpr fungl::Color sky{.r = 0.36F, .g = 0.8F, .b = 0.88F};
        constexpr fungl::Color blue{.r = 0.21F, .g = 0.38F, .b = 0.73F};
        constexpr fungl::Color navy{.r = 0.15F, .g = 0.22F, .b = 0.44F};
        constexpr fungl::Circle sun{.center = {.x = 195, .y = 81}, .radius = 42, .color = Paper};
        constexpr std::array peaks{
            fungl::Triangle{{.x = 80, .y = 240}, {.x = 226, .y = 92}, {.x = 400, .y = 240}, blue},
            fungl::Triangle{{.x = -62, .y = 240}, {.x = 119, .y = 56}, {.x = 300, .y = 240}, navy},
            fungl::Triangle{{.x = 79, .y = 97}, {.x = 119, .y = 56}, {.x = 159, .y = 97}, Paper},
            fungl::Triangle{{.x = -150, .y = 240}, {.x = 18, .y = 138}, {.x = 226, .y = 240}, blue},
        };
        art.clear(sky);
        art.draw(sun);

        for (const auto& peak : peaks)
        {
            art.draw(peak);
        }
    }

    auto Sunset(fungl::RenderTexture& art) -> void
    {
        constexpr fungl::Color coral{.r = 1, .g = 0.43F, .b = 0.38F};
        constexpr fungl::Color plum{.r = 0.45F, .g = 0.18F, .b = 0.42F};
        constexpr fungl::Circle sun{.center = {.x = 168, .y = 110}, .radius = 70, .color = Gold};
        constexpr fungl::Rectangle sea{.position = {.y = 118}, .size = Card, .color = plum};
        constexpr std::array ripples{
            fungl::Rectangle{.position = {.x = 106, .y = 124}, .size = {.width = 122, .height = 6}, .color = Gold},
            fungl::Rectangle{.position = {.x = 130, .y = 138}, .size = {.width = 92, .height = 5}, .color = Gold},
            fungl::Rectangle{.position = {.x = 142, .y = 151}, .size = {.width = 54, .height = 4}, .color = coral},
            fungl::Rectangle{.position = {.x = 168, .y = 162}, .size = {.width = 24, .height = 3}, .color = coral},
        };
        constexpr fungl::Circle coast{.center = {.x = 315, .y = 337}, .radius = 200, .color = Ink};
        art.clear(coral);
        art.draw(sun);
        art.draw(sea);

        for (const auto& ripple : ripples)
        {
            art.draw(ripple);
        }

        art.draw(coast);
    }

    auto Smile(fungl::RenderTexture& art) -> void
    {
        constexpr fungl::Point center{.x = SceneEditor::Radius, .y = SceneEditor::Radius};
        constexpr fungl::Circle face{.center = center, .radius = SceneEditor::Radius, .color = Gold, .outline = {.color = Paper, .thickness = 6}};
        constexpr fungl::Circle smile{.center = center, .radius = 42, .color = Ink};
        constexpr fungl::Circle mask{.center = {.x = 76, .y = 66}, .radius = 45, .color = Gold};
        constexpr fungl::Ellipse eye{.center = {.x = 57, .y = 63}, .radiusX = 6, .radiusY = 14, .color = Ink};
        constexpr fungl::RenderState shift{.transform = {.tx = 38}};
        art.clear({.a = 0});
        art.draw(face);
        art.draw(smile);
        art.draw(mask);
        art.draw(eye);
        art.draw(eye, shift);
    }
}

auto MakeCollage() -> std::expected<SceneEditor, fungl::Error>
{
    struct Layer
    {
        fungl::Size size;
        fungl::Point center;
        float degrees{};
        void (*paint)(fungl::RenderTexture&){};
    };

    constexpr std::array layers{Layer{.size = Card, .center = {.x = -126, .y = -30}, .degrees = -11, .paint = Mountains},
                                Layer{.size = Card, .center = {.x = 125, .y = 22}, .degrees = 9, .paint = Sunset},
                                Layer{.size = Sticker, .center = {.x = -12, .y = 88}, .degrees = -12, .paint = Smile}};
    constexpr fungl::Rectangle border{.size = Card, .color = {.a = 0}, .outline = {.color = Paper, .thickness = 12}};
    SceneEditor editor;

    for (const auto& layer : layers)
    {
        auto art = fungl::RenderTexture::create(layer.size, {.filter = fungl::TextureFilter::Linear});

        if (!art)
        {
            return std::unexpected{std::move(art.error())};
        }

        layer.paint(*art);

        if (layer.size == Card)
        {
            art->draw(border);
        }

        if (auto result = art->display(); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        // The captured sprite keeps the texture alive after the drawing target leaves scope.
        const fungl::Point origin{.x = static_cast<float>(layer.size.width) / 2, .y = static_cast<float>(layer.size.height) / 2};
        auto id = editor.scene.add(editor.scene.root(), fungl::Sprite{.texture = art->texture(), .origin = origin});

        if (!id)
        {
            return std::unexpected{std::move(id.error())};
        }

        const auto transform = fungl::Transform2D::translation(layer.center) * fungl::Transform2D::rotation(layer.degrees);

        if (auto result = editor.scene.setTransform(*id, transform); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        if (layer.size == Sticker)
        {
            editor.sticker = *id;
            editor.selected = *id;
        }
    }

    return editor;
}
