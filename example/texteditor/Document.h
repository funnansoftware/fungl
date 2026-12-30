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

    // The editor uses one column per Unicode code point, including provisional text.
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
    std::vector<std::string> lines_{""};
    Position caret_;
    std::size_t byte_{};
};
