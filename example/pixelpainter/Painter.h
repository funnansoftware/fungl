#pragma once

import std;
import fungl;

#include "../common/FileDialog.h"
#include "exportPng.h"

struct Layout;

struct Painter
{
    static constexpr std::size_t RedSwatch = 7;

    using Announce = std::function<void(std::string)>;

    explicit Painter(fungl::Image initial, Announce onSave = {});

    fungl::Image image;
    std::optional<fungl::Texture> texture;
    // Bounds of all pixels changed since the last upload.
    std::optional<fungl::TextureRect> dirty;
    std::deque<fungl::Image> history;
    std::size_t selected{RedSwatch};
    bool erasing{};
    bool tiledPreview{};
    bool suspended{};
    std::optional<int> hover;
    std::optional<int> previous;
    fungl::Pixel ink{};
    bool strokeChanged{};
    std::function<std::expected<void, fungl::Error>(const fungl::Image&, Png)> exportPng{ExportPng};
    std::optional<FileDialog::Mode> dialog;
    Announce announce;
    std::string_view status;
    std::chrono::steady_clock::time_point statusUntil;

    [[nodiscard]] auto previewSource() const -> fungl::TextureRect;
    [[nodiscard]] auto upload() -> std::expected<fungl::Texture, fungl::Error>;
    [[nodiscard]] auto capturePreview() -> std::expected<fungl::Image, fungl::Error>;
    auto togglePreview() -> void;
    auto clear() -> void;
    auto undo() -> void;
    auto save() -> void;
    auto opened(std::expected<fungl::Image, fungl::Error> loaded) -> void;
    auto finishDialog(std::expected<bool, fungl::Error> result) -> void;
    auto savePreview() -> void;
    auto saveScreenshot(const fungl::Window& window) -> void;
    auto endStroke() -> void;
    auto drag(const Layout& layout, fungl::Point point) -> void;
    auto press(const Layout& layout, fungl::Point point, bool rightClick = false) -> void;

private:
    auto showSaveResult(const std::expected<void, fungl::Error>& result, std::string_view success) -> void;
    auto markDirty(int x, int y) -> void;
    auto markDifferences(const fungl::Image& other) -> void;
    auto remember() -> void;
};
