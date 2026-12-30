#include "Artwork.h"

namespace
{
    using Mouse = fungl::EventMouse;
    using Key = fungl::EventKeyboard;
    using WindowEvent = fungl::EventWindow;

    constexpr int Bar = 54;
    constexpr fungl::Color Panel{.r = 0.1F, .g = 0.12F, .b = 0.19F};
    constexpr fungl::Color Text{.r = 0.94F, .g = 0.94F, .b = 1};
    constexpr fungl::Color Mint{.r = 0.32F, .g = 1, .b = 0.8F};

    [[nodiscard]] auto Board(fungl::Size size) -> fungl::RenderState
    {
        constexpr fungl::Point extent{.x = 800, .y = 430};
        const fungl::Viewport pane{.position = {.y = Bar}, .size = {.width = size.width, .height = std::max(0, size.height - (2 * Bar))}};
        const auto fit = std::min(static_cast<float>(size.width) / extent.x, static_cast<float>(pane.size.height) / extent.y);
        return {.viewport = pane, .camera = fungl::Camera{.position = fungl::Point{}, .zoom = fit > 0 ? fit : 1}};
    }

    auto Label(fungl::Window& window, fungl::Point at, int scale, fungl::Color color, std::string text) -> void
    {
        fungl::Text label;
        label.text = std::move(text);
        label.position = at;
        label.color = color;
        label.scale = scale;
        window.draw(label);
    }

    auto DrawBoard(fungl::Window& window, fungl::Size size) -> void
    {
        constexpr fungl::Color board{.r = 0.16F, .g = 0.19F, .b = 0.28F};
        constexpr fungl::Color grid{.r = 0.29F, .g = 0.33F, .b = 0.45F};
        constexpr int step = 28;
        window.draw(fungl::Rectangle{.position = {.y = Bar}, .size = {.width = size.width, .height = size.height - (2 * Bar)}, .color = board});

        for (int y = Bar + (step / 2); y < size.height - Bar; y += step)
        {
            for (int x = step / 2; x < size.width; x += step)
            {
                window.draw(fungl::Rectangle{
                    .position = {.x = static_cast<float>(x), .y = static_cast<float>(y)}, .size = {.width = 2, .height = 2}, .color = grid});
            }
        }
    }

    auto DrawSelection(fungl::Window& window, fungl::Bounds box) -> void
    {
        constexpr float half = 4;
        constexpr fungl::Size handle{.width = 8, .height = 8};
        const fungl::Size size{.width = static_cast<int>(std::ceil(box.right - box.left)),
                               .height = static_cast<int>(std::ceil(box.bottom - box.top))};
        window.draw(
            fungl::Rectangle{.position = {.x = box.left, .y = box.top}, .size = size, .color = {.a = 0}, .outline = {.color = Mint, .thickness = 2}});

        for (const auto x : {box.left, box.right})
        {
            for (const auto y : {box.top, box.bottom})
            {
                window.draw(fungl::Rectangle{
                    .position = {.x = x - half, .y = y - half}, .size = handle, .color = Mint, .outline = {.color = Panel, .thickness = 1}});
            }
        }
    }

    [[nodiscard]] auto Draw(fungl::Window& window, const SceneEditor& editor, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        window.clear(Panel);
        DrawBoard(window, size);
        fungl::Bounds box;

        {
            const fungl::RenderScope board{window, Board(size)};
            window.draw(editor.scene);

            if (editor.selected)
            {
                auto bounds =
                    window.viewMapping().and_then([&](const fungl::ViewMapping& view) { return editor.scene.bounds(*editor.selected, size, view); });

                if (!bounds)
                {
                    return std::unexpected{std::move(bounds.error())};
                }

                box = *bounds;
            }
        }

        // The returned box already includes camera placement and viewport clipping.
        if (!box.empty())
        {
            DrawSelection(window, box);
        }

        constexpr int compactWidth = 800;
        constexpr int narrowWidth = 420;
        constexpr float margin = 20;
        constexpr float top = 19;
        constexpr float statusWidth = 248;
        const int scale = size.width < compactWidth ? 1 : 2;
        Label(window, {.x = margin, .y = top}, scale, Text, "SCENE EDITOR");

        if (size.width >= compactWidth)
        {
            const auto status = box.empty() ? "NO SELECTION" : std::format("BOUNDS  {:.0f} x {:.0f}", box.right - box.left, box.bottom - box.top);
            Label(window, {.x = static_cast<float>(size.width) - statusWidth, .y = top}, scale, Mint, status);
        }

        constexpr float firstLine = 9;
        constexpr float secondLine = 31;
        const auto footer = static_cast<float>(size.height - Bar);
        const auto* gestures = size.width < narrowWidth ? "DRAG   PINCH   TWIST" : "DRAG TO MOVE   PINCH TO RESIZE   TWIST TO ROTATE";
        const auto* commands = size.width < narrowWidth ? "R ROTATE   F FRONT   H HIDE   A ALL" : "[R] ROTATE   [F] FRONT   [H] HIDE   [A] SHOW ALL";
        Label(window, {.x = margin, .y = footer + firstLine}, scale, Mint, gestures);
        Label(window, {.x = margin, .y = footer + secondLine}, scale, Text, commands);
        return window.display();
    }

    [[nodiscard]] auto Edit(fungl::Window& window, SceneEditor& editor) -> std::expected<void, fungl::Error>
    {
        const auto draw = [&] { return window.size().and_then([&](fungl::Size size) { return Draw(window, editor, size); }); };
        window.handleEvent(
            [&, draw](const WindowEvent& event) -> std::expected<void, fungl::Error>
            {
                if (event.type == WindowEvent::Type::Closed)
                {
                    window.close();
                }
                else if (event.type == WindowEvent::Type::LostFocus || event.type == WindowEvent::Type::Resized
                         || event.type == WindowEvent::Type::Minimized || event.type == WindowEvent::Type::Hidden)
                {
                    editor.endDrag();
                }
                else if (event.type == WindowEvent::Type::RedrawRequested)
                {
                    return draw();
                }

                return {};
            },
            [&](const Mouse& event)
            {
                return window.size().and_then([&](fungl::Size size)
                                              { return editor.mouse(event, size, fungl::ViewMapping{size}.nested(Board(size))); });
            },
            [&](const fungl::EventTouch& event)
            {
                return window.size().and_then([&](fungl::Size size)
                                              { return editor.touch(event, window.input(), size, fungl::ViewMapping{size}.nested(Board(size))); });
            },
            [&](const Key& event) -> std::expected<void, fungl::Error>
            {
                if (event.type == Key::Type::Pressed && !event.repeat)
                {
                    return editor.command(event.key);
                }

                return {};
            });

        while (window.isOpen())
        {
            if (auto frame = draw(); !frame)
            {
                return frame;
            }

            if (auto waited = window.waitEvents(); !waited)
            {
                return std::unexpected{std::move(waited.error())};
            }
        }

        return {};
    }
}

auto main() -> int
try
{
    constexpr fungl::Size size{.width = 960, .height = 640};
    auto window = fungl::Window::create({.title = "Scene Editor", .size = size});

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    auto editor = MakeCollage();

    if (!editor)
    {
        std::cerr << editor.error().message << '\n';
        return 1;
    }

    if (auto result = Edit(*window, *editor); !result)
    {
        std::cerr << result.error().message << '\n';
        return 1;
    }

    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
catch (...)
{
    std::cerr << "Unexpected error in Scene Editor\n";
    return 1;
}
