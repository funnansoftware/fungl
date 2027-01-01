#pragma once

import std;

class Document
{
public:
    struct Position
    {
        std::size_t row{};
        std::size_t column{};
        auto operator<=>(const Position&) const = default;
    };

    Document() = default;
    explicit Document(std::string_view input);

    // Each column represents one extended grapheme cluster.
    [[nodiscard]] static auto width(std::string_view text) -> std::size_t;
    [[nodiscard]] static auto prefix(std::string_view text, std::size_t columns) -> std::string_view;

    [[nodiscard]] auto caret() const -> Position;
    [[nodiscard]] auto lineCount() const -> std::size_t;
    [[nodiscard]] auto line(Position start, std::size_t columns) const -> std::string_view;
    [[nodiscard]] auto text() const -> std::string;
    [[nodiscard]] auto selected() const -> bool;
    [[nodiscard]] auto selection() const -> std::pair<Position, Position>;
    [[nodiscard]] auto selectedText() const -> std::string;
    [[nodiscard]] auto dirty() const -> bool;

    auto moveTo(Position position, bool extend = false) -> void;
    auto left(bool extend = false) -> void;
    auto right(bool extend = false) -> void;
    auto selectAll() -> void;
    auto insert(std::string_view input) -> void;
    auto backspace() -> void;
    auto erase() -> void;
    auto undo() -> void;
    auto redo() -> void;
    auto markSaved() -> void;

private:
    // Save only the rows replaced by an edit. Storing entire affected rows
    // also lets undo split a grapheme formed across an edit boundary.
    struct Edit
    {
        std::size_t row{};
        std::size_t count{};
        std::vector<std::string> rows;
        Position caret;
        Position anchor;
    };

    [[nodiscard]] auto normalizePaste(std::string_view input) const -> std::string;
    auto indexLine(std::size_t byte) -> void;
    [[nodiscard]] auto lineWidth() const -> std::size_t;
    [[nodiscard]] auto offset(std::size_t column) const -> std::size_t;
    [[nodiscard]] auto byteAt(Position position) const -> std::size_t;
    auto replace(Position first, Position last, std::string_view input) -> void;
    auto exchangeRows(Edit& edit) -> void;

    // Preserve each line's original terminator, even in mixed-ending files.
    std::vector<std::string> lines_{""};
    std::string_view ending_{"\n"};
    bool bom_{};
    Position caret_;
    Position anchor_;
    // Cache byte offsets only for the active line. ASCII columns are already byte offsets.
    std::vector<std::size_t> offsets_;
    std::vector<Edit> history_;
    std::size_t applied_{};
    std::optional<std::size_t> saved_{0};
};
