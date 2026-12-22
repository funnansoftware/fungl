#include "Document.h"

namespace
{
    // The bitmap font draws one cell per UTF-8 code point, including fallback glyphs.
    [[nodiscard]] auto Continuation(char byte) -> bool
    {
        constexpr unsigned mask = 0xC0;
        constexpr unsigned prefix = 0x80;
        return (static_cast<unsigned char>(byte) & mask) == prefix;
    }

    [[nodiscard]] auto Width(std::string_view text) -> std::size_t
    {
        return std::size(text) - static_cast<std::size_t>(std::ranges::count_if(text, Continuation));
    }

    [[nodiscard]] auto Prefix(std::string_view text, std::size_t columns) -> std::string_view
    {
        if (columns >= std::size(text))
        {
            return text;
        }

        std::size_t bytes{};

        while (bytes < std::size(text) && columns > 0)
        {
            ++bytes;
            --columns;

            while (bytes < std::size(text) && Continuation(text.at(bytes)))
            {
                ++bytes;
            }
        }

        return text.substr(0, bytes);
    }

    [[nodiscard]] auto SplitLines(std::string_view input) -> std::vector<std::string>
    {
        constexpr unsigned char del = 0x7F;
        std::vector<std::string> lines(1);
        char previous{};

        for (const char byte : input)
        {
            if (byte == '\r' || (byte == '\n' && previous != '\r'))
            {
                lines.emplace_back();
            }
            else if (byte == '\t')
            {
                lines.back() += "    ";
            }
            else if (static_cast<unsigned char>(byte) >= ' ' && static_cast<unsigned char>(byte) != del)
            {
                lines.back() += byte;
            }

            previous = byte;
        }

        return lines;
    }
}

Document::Document(std::string_view input) : lines_{SplitLines(input)}
{
}

auto Document::caret() const -> Position
{
    return caret_;
}

auto Document::lineCount() const -> std::size_t
{
    return std::size(lines_);
}

auto Document::line(Position start, std::size_t columns) const -> std::string_view
{
    if (start.row >= lineCount())
    {
        return {};
    }

    std::string_view text = lines_.at(start.row);
    text.remove_prefix(std::size(Prefix(text, start.column)));
    return Prefix(text, columns);
}

auto Document::moveTo(Position position) -> void
{
    caret_.row = std::min(position.row, lineCount() - 1);
    const auto prefix = Prefix(lines_.at(caret_.row), position.column);
    byte_ = std::size(prefix);
    caret_.column = Width(prefix);
}

auto Document::left() -> void
{
    if (caret_.column > 0)
    {
        --caret_.column;
        --byte_;

        while (byte_ > 0 && Continuation(lines_.at(caret_.row).at(byte_)))
        {
            --byte_;
        }
    }
    else if (caret_.row > 0)
    {
        moveTo({.row = caret_.row - 1, .column = std::string_view::npos});
    }
}

auto Document::right() -> void
{
    const auto suffix = std::string_view{lines_.at(caret_.row)}.substr(byte_);

    if (!std::empty(suffix))
    {
        ++caret_.column;
        byte_ += std::size(Prefix(suffix, 1));
    }
    else if (caret_.row + 1 < lineCount())
    {
        moveTo({.row = caret_.row + 1, .column = 0});
    }
}

auto Document::insert(std::string_view input) -> void
{
    auto added = SplitLines(input);
    auto& current = lines_.at(caret_.row);

    if (std::size(added) == 1)
    {
        current.insert(byte_, added.front());
        byte_ += std::size(added.front());
        caret_.column += Width(added.front());
        return;
    }

    // Splice the whole paste at once, keeping the caret before the original suffix.
    const auto end = std::size(added.back());
    added.back().append(current, byte_);
    current.replace(byte_, std::string::npos, added.front());
    const auto after = std::next(std::begin(lines_), static_cast<std::ptrdiff_t>(caret_.row + 1));
    lines_.insert(after, std::make_move_iterator(std::next(std::begin(added))), std::make_move_iterator(std::end(added)));
    caret_.row += std::size(added) - 1;
    byte_ = end;
    caret_.column = Width(std::string_view{lines_.at(caret_.row)}.substr(0, end));
}

auto Document::backspace() -> void
{
    if (caret_.row != 0 || caret_.column != 0)
    {
        left();
        erase();
    }
}

auto Document::erase() -> void
{
    auto& current = lines_.at(caret_.row);

    if (byte_ < std::size(current))
    {
        const auto suffix = std::string_view{current}.substr(byte_);
        current.erase(byte_, std::size(Prefix(suffix, 1)));
    }
    else if (caret_.row + 1 < lineCount())
    {
        current += lines_.at(caret_.row + 1);
        lines_.erase(std::next(std::begin(lines_), static_cast<std::ptrdiff_t>(caret_.row + 1)));
    }
}
