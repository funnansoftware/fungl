#include "Document.h"

#include "Grapheme.h"

namespace
{
    constexpr std::string_view Bom = "\xEF\xBB\xBF";

    auto AppendRow(std::string& result, std::string_view row) -> void
    {
        // Editing a mixed-ending file can leave a bare CR immediately
        // before an empty LF row. Encode that second break as CRLF so
        // opening the saved file still gives two separate line breaks.
        if (result.ends_with('\r') && row.starts_with('\n'))
        {
            result += '\r';
        }

        result += row;
    }

    [[nodiscard]] auto Content(std::string_view line) -> std::string_view
    {
        if (line.ends_with('\n'))
        {
            line.remove_suffix(1);
        }

        if (line.ends_with('\r'))
        {
            line.remove_suffix(1);
        }

        return line;
    }

    [[nodiscard]] auto SplitLines(std::string_view input) -> std::vector<std::string>
    {
        std::vector<std::string> lines;

        for (auto end = input.find_first_of("\r\n"); end != std::string_view::npos; end = input.find_first_of("\r\n"))
        {
            end += input.substr(end).starts_with("\r\n") ? 2U : 1U;
            lines.emplace_back(input.substr(0, end));
            input.remove_prefix(end);
        }

        lines.emplace_back(input);
        return lines;
    }
}

Document::Document(std::string_view input) : bom_{input.starts_with(Bom)}
{
    lines_ = SplitLines(input.substr(bom_ ? std::size(Bom) : 0));

    if (lines_.front().ends_with("\r\n"))
    {
        ending_ = "\r\n";
    }
    else if (lines_.front().ends_with('\r'))
    {
        ending_ = "\r";
    }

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
    const std::string_view text = Content(lines_[caret_.row]);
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
    return std::empty(offsets_) ? std::size(Content(lines_[caret_.row])) : std::size(offsets_) - 1;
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

    std::string_view text = Content(lines_[start.row]);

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

auto Document::text() const -> std::string
{
    std::string result{bom_ ? Bom : ""};

    for (const auto& row : lines_)
    {
        AppendRow(result, row);
    }

    return result;
}

auto Document::selected() const -> bool
{
    return anchor_ != caret_;
}

auto Document::selection() const -> std::pair<Position, Position>
{
    return std::minmax(anchor_, caret_);
}

auto Document::byteAt(Position position) const -> std::size_t
{
    return position.row == caret_.row ? offset(position.column) : std::size(prefix(Content(lines_[position.row]), position.column));
}

auto Document::selectedText() const -> std::string
{
    const auto [first, last] = selection();
    std::string result;

    for (const auto i : std::views::iota(first.row, last.row + 1))
    {
        const auto start = i == first.row ? byteAt(first) : 0;
        const auto end = i == last.row ? byteAt(last) : std::size(lines_[i]);
        AppendRow(result, std::string_view{lines_[i]}.substr(start, end - start));
    }

    return result;
}

auto Document::moveTo(Position position, bool extend) -> void
{
    const auto row = std::min(position.row, lineCount() - 1);

    if (row != caret_.row)
    {
        caret_.row = row;
        indexLine(0);
    }

    caret_.column = std::min(position.column, lineWidth());

    if (!extend)
    {
        anchor_ = caret_;
    }
}

auto Document::left(bool extend) -> void
{
    if (!extend && selected())
    {
        moveTo(selection().first);
    }
    else if (caret_.column > 0)
    {
        moveTo({.row = caret_.row, .column = caret_.column - 1}, extend);
    }
    else if (caret_.row > 0)
    {
        moveTo({.row = caret_.row - 1, .column = std::string_view::npos}, extend);
    }
}

auto Document::right(bool extend) -> void
{
    if (!extend && selected())
    {
        moveTo(selection().second);
    }
    else if (caret_.column < lineWidth())
    {
        moveTo({.row = caret_.row, .column = caret_.column + 1}, extend);
    }
    else if (caret_.row + 1 < lineCount())
    {
        moveTo({.row = caret_.row + 1}, extend);
    }
}

auto Document::selectAll() -> void
{
    anchor_ = {};
    moveTo({.row = lineCount() - 1, .column = std::string_view::npos}, true);
}

// Exchange the live rows with the saved rows. The same operation redoes an undo.
auto Document::exchangeRows(Edit& edit) -> void
{
    const auto begin = std::next(std::begin(lines_), static_cast<std::ptrdiff_t>(edit.row));
    const auto end = std::next(begin, static_cast<std::ptrdiff_t>(edit.count));
    std::vector<std::string> old{std::make_move_iterator(begin), std::make_move_iterator(end)};
    const auto common = std::min(edit.count, std::size(edit.rows));
    const auto added = std::next(std::begin(edit.rows), static_cast<std::ptrdiff_t>(common));
    const auto next = std::move(std::begin(edit.rows), added, begin);

    if (next != end)
    {
        lines_.erase(next, end);
    }
    else if (added != std::end(edit.rows))
    {
        lines_.insert(end, std::make_move_iterator(added), std::make_move_iterator(std::end(edit.rows)));
    }

    edit.count = std::size(edit.rows);
    edit.rows = std::move(old);
    std::swap(caret_, edit.caret);
    std::swap(anchor_, edit.anchor);
    indexLine(std::size(prefix(Content(lines_[caret_.row]), caret_.column)));
}

auto Document::replace(Position first, Position last, std::string_view input) -> void
{
    auto rows = SplitLines(input);
    rows.front().insert(0, lines_[first.row], 0, byteAt(first));
    const auto end = std::size(rows.back());
    rows.back().append(lines_[last.row], byteAt(last));

    if (first.row == last.row && std::size(rows) == 1 && rows.front() == lines_[first.row])
    {
        moveTo(last);
        return;
    }

    history_.resize(applied_);

    if (saved_ && *saved_ > applied_)
    {
        saved_.reset();
    }

    const Position after{.row = first.row + std::size(rows) - 1};
    auto& edit =
        history_.emplace_back(Edit{.row = first.row, .count = last.row - first.row + 1, .rows = std::move(rows), .caret = after, .anchor = after});
    exchangeRows(edit);
    ++applied_;
    // A splice can join characters on either side of the insertion.
    indexLine(end);
    anchor_ = caret_;
}

auto Document::normalizePaste(std::string_view input) const -> std::string
{
    constexpr unsigned char del = 0x7F;
    std::string result;
    char previous{};

    for (const char byte : input)
    {
        if (byte == '\r' || (byte == '\n' && previous != '\r'))
        {
            result += ending_;
        }
        else if (byte == '\t')
        {
            result += "    ";
        }
        else if (static_cast<unsigned char>(byte) >= ' ' && static_cast<unsigned char>(byte) != del)
        {
            result += byte;
        }

        previous = byte;
    }

    return result;
}

auto Document::insert(std::string_view input) -> void
{
    const auto normalized = normalizePaste(input);

    if (!std::empty(normalized))
    {
        const auto [first, last] = selection();
        replace(first, last, normalized);
    }
}

auto Document::backspace() -> void
{
    if (selected())
    {
        erase();
    }
    else if (caret_.column > 0)
    {
        replace({.row = caret_.row, .column = caret_.column - 1}, caret_, {});
    }
    else if (caret_.row > 0)
    {
        const auto row = caret_.row - 1;
        replace({.row = row, .column = width(Content(lines_[row]))}, caret_, {});
    }
}

auto Document::erase() -> void
{
    if (selected())
    {
        const auto [first, last] = selection();
        replace(first, last, {});
    }
    else if (caret_.column < lineWidth())
    {
        replace(caret_, {.row = caret_.row, .column = caret_.column + 1}, {});
    }
    else if (caret_.row + 1 < lineCount())
    {
        replace(caret_, {.row = caret_.row + 1}, {});
    }
}

auto Document::undo() -> void
{
    if (applied_ > 0)
    {
        exchangeRows(history_[--applied_]);
    }
}

auto Document::redo() -> void
{
    if (applied_ < std::size(history_))
    {
        exchangeRows(history_[applied_++]);
    }
}

auto Document::dirty() const -> bool
{
    return saved_ != applied_;
}

auto Document::markSaved() -> void
{
    saved_ = applied_;
}
