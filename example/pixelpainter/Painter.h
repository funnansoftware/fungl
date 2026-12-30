#pragma once

import std;
import fungl;

struct Layout;

struct Painter
{
    static constexpr std::size_t RedSwatch = 7;

    explicit Painter(fungl::Image initial);

    fungl::Image image;
    std::optional<fungl::Texture> texture;
    // Bounds of all pixels changed since the last upload.
    std::optional<fungl::TextureRect> dirty;
    std::deque<fungl::Image> history;
    std::size_t selected{RedSwatch};
    bool erasing{};
    bool tiledPreview{};
    std::optional<int> hover;
    std::optional<int> previous;
    fungl::Pixel ink{};
    bool strokeChanged{};
    std::string_view status;
    std::chrono::steady_clock::time_point statusUntil;

    [[nodiscard]] auto previewSource() const -> fungl::TextureRect;
    [[nodiscard]] auto upload() -> std::expected<fungl::Texture, fungl::Error>;
    [[nodiscard]] auto capturePreview() -> std::expected<fungl::Image, fungl::Error>;
    auto togglePreview() -> void;
    auto undo() -> void;
    auto save() -> void;
    auto savePreview() -> void;
    auto saveScreenshot(const fungl::Window& window) -> void;
    auto endStroke() -> void;
    auto move(const Layout& layout, fungl::Point point) -> void;
    auto press(const Layout& layout, fungl::Point point, bool rightClick = false) -> void;

private:
    auto showSaveResult(const std::expected<void, fungl::Error>& result, std::string_view success) -> void;
    auto markDirty(int x, int y) -> void;
    auto markDifferences(const fungl::Image& other) -> void;
    auto remember() -> void;
};
