#ifndef FUNGL_EXAMPLE_TEXTEDITOR_DOCUMENT_H
#define FUNGL_EXAMPLE_TEXTEDITOR_DOCUMENT_H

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

#endif
