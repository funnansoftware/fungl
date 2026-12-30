#pragma once

import std;

class Document
{
public:
    struct Position
    {
        std::size_t row{};
        std::size_t column{};
    };

    Document() = default;
    explicit Document(std::string_view input);

    // Each column represents one extended grapheme cluster.
    [[nodiscard]] static auto width(std::string_view text) -> std::size_t;
    [[nodiscard]] static auto prefix(std::string_view text, std::size_t columns) -> std::string_view;

    [[nodiscard]] auto caret() const -> Position;
    [[nodiscard]] auto lineCount() const -> std::size_t;
    [[nodiscard]] auto line(Position start, std::size_t columns) const -> std::string_view;

    auto moveTo(Position position) -> void;
    auto left() -> void;
    auto right() -> void;
    auto insert(std::string_view input) -> void;
    auto backspace() -> void;
    auto erase() -> void;

private:
    auto indexLine(std::size_t byte) -> void;
    [[nodiscard]] auto lineWidth() const -> std::size_t;
    [[nodiscard]] auto offset(std::size_t column) const -> std::size_t;

    std::vector<std::string> lines_{""};
    Position caret_;
    // Cache byte offsets only for the active line. ASCII columns are already byte offsets.
    std::vector<std::size_t> offsets_;
};
