#include "Document.h"

#include "Grapheme.h"

namespace
{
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
    indexLine(0);
}

auto Document::width(std::string_view text) -> std::size_t
{
    if (IsPlainAscii(text))
    {
        return std::size(text);
    }

    std::size_t columns{};

    while (!std::empty(text))
    {
        std::ignore = TakeGrapheme(text);
        ++columns;
    }

    return columns;
}

auto Document::prefix(std::string_view text, std::size_t columns) -> std::string_view
{
    if (columns >= std::size(text))
    {
        return text;
    }

    // Look one byte beyond the cut in case a combining mark follows the last ASCII letter.
    if (IsPlainAscii(text.substr(0, columns + 1)))
    {
        return text.substr(0, columns);
    }

    auto remaining = text;

    while (!std::empty(remaining) && columns > 0)
    {
        std::ignore = TakeGrapheme(remaining);
        --columns;
    }

    return text.substr(0, std::size(text) - std::size(remaining));
}

auto Document::indexLine(std::size_t byte) -> void
{
    const std::string_view text = lines_[caret_.row];
    offsets_.clear();

    if (IsPlainAscii(text))
    {
        caret_.column = byte;
        return;
    }

    auto remaining = text;
    offsets_.push_back(0);

    while (!std::empty(remaining))
    {
        std::ignore = TakeGrapheme(remaining);
        offsets_.push_back(std::size(text) - std::size(remaining));
    }

    // An edit can join characters across the splice. Keep the caret after the new cluster.
    const auto boundary = std::ranges::lower_bound(offsets_, byte);
    caret_.column = static_cast<std::size_t>(std::distance(std::begin(offsets_), boundary));
}

auto Document::lineWidth() const -> std::size_t
{
    return std::empty(offsets_) ? std::size(lines_[caret_.row]) : std::size(offsets_) - 1;
}

auto Document::offset(std::size_t column) const -> std::size_t
{
    return std::empty(offsets_) ? column : offsets_[column];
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

    std::string_view text = lines_[start.row];

    if (start.row == caret_.row)
    {
        const auto count = lineWidth();
        const auto first = std::min(start.column, count);
        const auto last = first + std::min(columns, count - first);
        return text.substr(offset(first), offset(last) - offset(first));
    }

    text.remove_prefix(std::size(prefix(text, start.column)));
    return prefix(text, columns);
}

auto Document::moveTo(Position position) -> void
{
    const auto row = std::min(position.row, lineCount() - 1);

    if (row != caret_.row)
    {
        caret_.row = row;
        indexLine(0);
    }

    caret_.column = std::min(position.column, lineWidth());
}

auto Document::left() -> void
{
    if (caret_.column > 0)
    {
        --caret_.column;
    }
    else if (caret_.row > 0)
    {
        moveTo({.row = caret_.row - 1, .column = std::string_view::npos});
    }
}

auto Document::right() -> void
{
    if (caret_.column < lineWidth())
    {
        ++caret_.column;
    }
    else if (caret_.row + 1 < lineCount())
    {
        moveTo({.row = caret_.row + 1, .column = 0});
    }
}

auto Document::insert(std::string_view input) -> void
{
    auto added = SplitLines(input);
    auto& current = lines_[caret_.row];
    const auto byte = offset(caret_.column);

    if (std::size(added) == 1)
    {
        current.insert(byte, added.front());

        if (std::empty(offsets_) && IsPlainAscii(added.front()))
        {
            caret_.column += std::size(added.front());
        }
        else
        {
            indexLine(byte + std::size(added.front()));
        }

        return;
    }

    // Splice the whole paste at once, keeping the caret before the original suffix.
    const auto end = std::size(added.back());
    added.back().append(current, byte);
    current.replace(byte, std::size(current) - byte, added.front());
    const auto after = std::next(std::begin(lines_), static_cast<std::ptrdiff_t>(caret_.row + 1));
    lines_.insert(after, std::make_move_iterator(std::next(std::begin(added))), std::make_move_iterator(std::end(added)));
    caret_.row += std::size(added) - 1;
    indexLine(end);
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
    auto& current = lines_[caret_.row];
    const auto byte = offset(caret_.column);

    if (byte < std::size(current))
    {
        current.erase(byte, offset(caret_.column + 1) - byte);

        if (!std::empty(offsets_))
        {
            indexLine(byte);
        }
    }
    else if (caret_.row + 1 < lineCount())
    {
        current += lines_[caret_.row + 1];
        lines_.erase(std::next(std::begin(lines_), static_cast<std::ptrdiff_t>(caret_.row + 1)));
        indexLine(byte);
    }
}
