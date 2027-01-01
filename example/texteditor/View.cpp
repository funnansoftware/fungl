#include "View.h"

#include "Document.h"
#include "Grapheme.h"

namespace
{
    constexpr int Scale = 2;
    constexpr int Cell = 6 * Scale;
    constexpr int Pitch = 22;
    constexpr int Header = 56;
    constexpr int Footer = 44;
    constexpr int Margin = 12;
    constexpr int FirstRow = Header + Margin;
    constexpr int Gutter = 96;
    constexpr int Origin = Gutter + 16;
    constexpr int Track = 24;
    constexpr int TextInset = 4;
    constexpr fungl::Color Paper{.r = 0.064F, .g = 0.083F, .b = 0.116F};
    constexpr fungl::Color Bar{.r = 0.097F, .g = 0.128F, .b = 0.17F};
    constexpr fungl::Color Rule{.r = 0.17F, .g = 0.22F, .b = 0.28F};
    constexpr fungl::Color Highlight{.r = 0.104F, .g = 0.2F, .b = 0.24F};
    constexpr fungl::Color Ink{.r = 0.84F, .g = 0.88F, .b = 0.93F};
    constexpr fungl::Color Muted{.r = 0.53F, .g = 0.62F, .b = 0.72F};
    constexpr fungl::Color Mint{.r = 0.43F, .g = 0.94F, .b = 0.78F};
    constexpr fungl::Color Selection{.r = 0.24F, .g = 0.38F, .b = 0.51F};
    constexpr fungl::Color Gold{.r = 1.0F, .g = 0.78F, .b = 0.46F};

    [[nodiscard]] auto Point(int x, int y) -> fungl::Point
    {
        return {.x = static_cast<float>(x), .y = static_cast<float>(y)};
    }

    auto Fill(fungl::Window& window, int x, int y, int width, int height, fungl::Color color) -> void
    {
        window.draw(fungl::Rectangle{.position = Point(x, y), .size = {.width = width, .height = height}, .color = color});
    }

    auto Label(fungl::Window& window, fungl::Text& label, int x, int y, fungl::Color color) -> void
    {
        label.position = Point(x, y);
        label.color = color;
        label.scale = Scale;
        window.draw(label);
    }

    [[nodiscard]] auto Right(int edge, const fungl::Text& label) -> int
    {
        return edge - (Cell * static_cast<int>(std::size(label.text)));
    }
}

View::View(std::string name) : name_{std::move(name)}, sampleStart_{std::chrono::steady_clock::now()}
{
    title_.text = "TEXT EDITOR";
    controls_.text = "F3 Open   F4 Save";
    timing_.text = "Type, paste or scroll to measure";
}

auto View::notice(std::string message) -> void
{
    timing_.text = std::move(message);
}

auto View::setName(std::string name) -> void
{
    name_ = std::move(name);
}

auto View::loadFont(const std::filesystem::path& path) -> std::expected<void, fungl::Error>
{
    if (path.empty())
    {
        font_.reset();
        file_ = {};
        lines_.clear();
        return {};
    }

    constexpr float size = 16;
    auto font = fungl::Font::create(path, size);

    if (!font)
    {
        return std::unexpected{std::move(font.error())};
    }

    font_ = *std::move(font);
    file_ = fungl::Text{*font_};
    lines_.clear();
    return {};
}

auto View::compose(const Document& document, const fungl::EventTextEditing& update) -> void
{
    if ((!focused_ && !std::empty(update.text)) || (!composing() && std::empty(update.text)))
    {
        return;
    }

    // Keep the preview on a single line without changing the committed document.
    preedit_ = update.text;
    std::ranges::replace_if(preedit_, [](unsigned char byte) { return byte < ' '; }, ' ');
    // IME offsets count code points. Round a cursor forward and expand a selection to whole cells.
    const auto start = update.start.value_or(std::string_view::npos);
    const auto end = start + std::min(update.length, std::string_view::npos - start);
    std::string_view remaining = preedit_;
    std::size_t index{};
    cursor_ = 0;
    selected_ = 0;

    while (index < end && !std::empty(remaining))
    {
        index += TakeGrapheme(remaining).codePoints;

        if (index <= start || update.length == 0)
        {
            ++cursor_;
        }
        else
        {
            ++selected_;
        }
    }

    preeditWidth_ = cursor_ + selected_ + Document::width(remaining);

    // Cancelling while reading another page should not jump back to the caret.
    if (composing() || (document.caret().row >= top_ && document.caret().row - top_ < page()))
    {
        reveal(document);
    }
    else
    {
        left_ = std::min(left_, document.caret().column);
    }
}

auto View::composing() const -> bool
{
    return !std::empty(preedit_);
}

auto View::focus(bool focused) -> void
{
    focused_ = focused;
    nextBlink_.reset();
    invalidateTextInputArea();
}

auto View::invalidateTextInputArea() -> void
{
    areaDirty_ = true;
}

auto View::caretArea(const Document& document) -> std::optional<fungl::Viewport>
{
    const auto [row, column] = document.caret();
    const auto caret = column + cursor_;

    if (!focused_ || row < top_ || row - top_ >= page())
    {
        return std::nullopt;
    }

    const auto& line = lines_[row - top_];

    if (font_)
    {
        // drawFontLine propagates layout failures before the frame is presented.
        const auto prepared = fontLine(document, row);

        if (!prepared)
        {
            return std::nullopt;
        }
    }

    const int x = xAt(line, caret);
    const int y = rowY(row);

    if (x < Origin || x >= Origin + (static_cast<int>(columns_) * Cell) || x >= size_.width - Track || y + Pitch > size_.height - Footer)
    {
        return std::nullopt;
    }

    return fungl::Viewport{.position = Point(x, y), .size = {.width = 1, .height = Pitch}};
}

auto View::caretForFrame(const Document& document, std::chrono::steady_clock::time_point now) -> std::optional<fungl::Viewport>
{
    const auto caret = caretArea(document);

    if (!caret || composing())
    {
        nextBlink_.reset();
        return caret;
    }

    constexpr auto interval = std::chrono::milliseconds{550};

    if (!nextBlink_)
    {
        caretLit_ = true;
        nextBlink_ = now + interval;
    }
    else if (now >= *nextBlink_)
    {
        // A long frame can span several blinks. Keep the original cadence.
        const auto changes = (now - *nextBlink_) / interval + 1;
        caretLit_ = (changes % 2 == 0) ? caretLit_ : !caretLit_;
        *nextBlink_ += interval * changes;
    }

    return caretLit_ ? caret : std::nullopt;
}

auto View::waitTimeout(std::chrono::steady_clock::time_point now) const -> std::optional<std::chrono::milliseconds>
{
    if (!nextBlink_)
    {
        return std::nullopt;
    }

    using std::chrono::milliseconds;
    return std::max(milliseconds::zero(), std::chrono::ceil<milliseconds>(*nextBlink_ - now));
}

auto View::updateTextInputArea(fungl::Window& window, const std::optional<fungl::Viewport>& caret) -> std::expected<void, fungl::Error>
{
    if (!areaDirty_ && caret == lastCaret_)
    {
        return {};
    }

    // Cocoa positions candidates at the rectangle's left edge. Start there
    // and leave the rest of the visible line available for composition.
    auto area = caret;

    if (area)
    {
        const int offset = static_cast<int>(area->position.x) - Origin;
        area->size.width = (static_cast<int>(columns_) * Cell) - offset;
    }

    if (auto result = window.setTextInputArea(area); !result)
    {
        return result;
    }

    lastCaret_ = caret;
    areaDirty_ = false;
    return {};
}

auto View::page() const -> std::size_t
{
    return std::size(lines_);
}

auto View::lastTop(const Document& document) const -> std::size_t
{
    return document.lineCount() - std::min(page(), document.lineCount());
}

auto View::thumb(const Document& document) const -> Thumb
{
    const int height = static_cast<int>(page()) * Pitch;
    const auto last = lastTop(document);

    if (last == 0)
    {
        return {.height = height, .travel = 0, .offset = 0};
    }

    const auto fraction = static_cast<double>(page()) / static_cast<double>(document.lineCount());
    // Leave space to drag even when only one row fits in the window.
    const int minimum = std::min(Pitch, height / 2);
    const int length = std::max(minimum, static_cast<int>(height * fraction));
    const int travel = height - length;
    return {.height = length, .travel = travel, .offset = static_cast<double>(top_) * travel / static_cast<double>(last)};
}

auto View::resize(const fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>
{
    auto size = window.size();

    if (!size)
    {
        return std::unexpected{std::move(size.error())};
    }

    resize(*size, document);
    return {};
}

auto View::resize(fungl::Size size, const Document& document) -> void
{
    if (size == size_ && page() != 0)
    {
        return;
    }

    release();
    invalidateTextInputArea();
    const auto row = document.caret().row;
    const bool following = page() == 0 || (row >= top_ && row - top_ < page());
    size_ = size;
    const int height = size.height - FirstRow - Margin - Footer;
    const auto rows = static_cast<std::size_t>(std::max(1, height / Pitch));
    lines_.resize(rows, Row{.label = font_ ? fungl::Text{*font_} : fungl::Text{}, .content = {}, .bytes = {}, .stops = {}});
    numbers_.resize(page());
    const auto columns = static_cast<std::size_t>(std::max(1, (size.width - Origin - Track) / Cell));

    if (columns > columns_)
    {
        left_ -= std::min(left_, columns - columns_);
        scrollX_ = std::max(0, scrollX_ - (static_cast<int>(columns - columns_) * Cell));
    }

    columns_ = columns;

    if (following)
    {
        reveal(document);
    }
    else
    {
        // Resizing while reading elsewhere should keep the same first line.
        top_ = std::min(top_, lastTop(document));
    }
}

auto View::reveal(const Document& document) -> void
{
    const auto follow = [](std::size_t start, std::size_t count, std::size_t caret)
    {
        if (caret < start)
        {
            return caret;
        }

        return caret - start >= count ? caret + 1 - count : start;
    };

    top_ = std::min(follow(top_, page(), document.caret().row), lastTop(document));
    const auto column = document.caret().column + cursor_;

    if (font_ && page() != 0)
    {
        if (const auto prepared = fontLine(document, document.caret().row))
        {
            const auto& stops = (*prepared)->stops;
            const int x = stops[std::min(column, std::size(stops) - 1)];
            scrollX_ = std::clamp(scrollX_, x - (static_cast<int>(columns_) * Cell) + Cell, x);
        }
    }
    else
    {
        left_ = follow(left_, columns_, column);
    }
    nextBlink_.reset();
}

auto View::scroll(const Document& document, float lines) -> void
{
    // Accumulate high-resolution trackpad deltas while keeping whole rows on screen.
    remainder_ += lines;
    const auto whole = std::trunc(remainder_);
    remainder_ -= whole;
    const auto next = static_cast<double>(top_) + whole;
    top_ = static_cast<std::size_t>(std::clamp(next, 0.0, static_cast<double>(lastTop(document))));
}

auto View::movePage(Document& document, bool down, bool extend) -> void
{
    const auto [row, column] = document.caret();
    const auto from = std::clamp(row, top_, top_ + page() - 1);
    top_ = down ? std::min(top_ + page(), lastTop(document)) : top_ - std::min(top_, page());
    document.moveTo({.row = down ? from + page() : from - std::min(from, page()), .column = column}, extend);
}

auto View::press(Document& document, fungl::Point point) -> void
{
    release();
    const auto y = point.y - FirstRow;

    if (y < 0 || y >= static_cast<float>(page() * Pitch))
    {
        return;
    }

    if (point.x >= static_cast<float>(size_.width - Track))
    {
        const auto bar = thumb(document);
        const auto start = std::floor(bar.offset);

        if (y < start || y >= start + bar.height)
        {
            const auto fraction = static_cast<double>(y) / static_cast<double>(page() * Pitch);
            top_ = static_cast<std::size_t>(std::round(fraction * static_cast<double>(lastTop(document))));
        }

        if (bar.travel > 0)
        {
            // Keep the fractional offset. One pixel can represent hundreds of lines.
            grabOffset_ = y - thumb(document).offset;
        }

        return;
    }

    selecting_ = true;
    hit(document, point, false);
}

auto View::hit(Document& document, fungl::Point point, bool extend) -> void
{
    const auto y = std::clamp(point.y - FirstRow, 0.0F, static_cast<float>((page() * Pitch) - 1));
    const auto row = std::min(top_ + static_cast<std::size_t>(y / Pitch), document.lineCount() - 1);
    const float x = std::max(0.0F, point.x - Origin);
    auto column = left_ + static_cast<std::size_t>(std::round(x / Cell));

    if (font_)
    {
        const auto prepared = fontLine(document, row);

        if (!prepared)
        {
            return;
        }

        // Compare only grapheme midpoints. Never land inside a combining sequence.
        const auto& stops = (*prepared)->stops;
        const auto intervals = std::views::iota(0UZ, std::size(stops) - 1);
        const auto right = std::ranges::partition_point(
            intervals, [&](std::size_t i)
            { return std::midpoint(static_cast<double>(stops[i]), static_cast<double>(stops[i + 1])) <= static_cast<double>(x) + scrollX_; });
        column = static_cast<std::size_t>(right - std::begin(intervals));
    }

    document.moveTo({.row = row, .column = column}, extend);
    reveal(document);
}

auto View::select(Document& document, fungl::Point point) -> bool
{
    if (!selecting_)
    {
        return false;
    }

    hit(document, point, true);
    return true;
}

auto View::drag(const Document& document, float y) -> bool
{
    if (!grabOffset_)
    {
        return false;
    }

    const auto bar = thumb(document);

    if (bar.travel == 0)
    {
        release();
        return false;
    }

    const auto offset = std::clamp(y - FirstRow - *grabOffset_, 0.0, static_cast<double>(bar.travel));
    top_ = static_cast<std::size_t>(std::round(offset * static_cast<double>(lastTop(document)) / bar.travel));
    return true;
}

auto View::release() -> void
{
    grabOffset_.reset();
    selecting_ = false;
}

auto View::drawBars(fungl::Window& window, const Document& document) -> void
{
    constexpr int titleY = 21;
    constexpr int edge = 24;
    constexpr int fileX = 224;
    constexpr int fpsSpace = 150;
    constexpr int controlsSpace = 300;
    constexpr int wide = 1040;
    const int bottom = size_.height - Footer;
    const int statusY = bottom + 15;
    const int right = size_.width - edge;

    Fill(window, 0, 0, size_.width, Header, Bar);
    Fill(window, 0, Header - 1, size_.width, 1, Rule);
    Fill(window, 0, bottom, size_.width, Footer, Bar);
    Fill(window, 0, bottom, size_.width, 1, Rule);
    constexpr int iconTop = 18;
    constexpr int iconWidth = 22;
    constexpr int iconStep = 8;
    constexpr int inset = 16;
    Fill(window, edge, iconTop, iconWidth, 4, Mint);
    Fill(window, edge, iconTop + iconStep, inset, 4, Mint);
    Fill(window, edge, iconTop + (iconStep * 2), iconWidth, 4, Mint);
    Label(window, title_, edge + iconWidth + inset, titleY, Ink);

    const int fileSpace = size_.width - fileX - fpsSpace - (size_.width >= wide ? controlsSpace : 0);

    if (fileSpace > Cell)
    {
        auto caption = std::format("{}{}   {} lines", document.dirty() ? "* " : "", name_, document.lineCount());

        if (font_)
        {
            // Clip in pixels to keep the filename's UTF-8 intact.
            std::ranges::replace_if(caption, [](unsigned char byte) { return byte < ' '; }, ' ');
            file_.text = std::move(caption);
            file_.position = Point(0, 1);
            file_.color = Muted;
            const fungl::Viewport clip{.position = Point(fileX, (Header - Pitch) / 2), .size = {.width = fileSpace, .height = Pitch}};
            window.draw(file_, {.viewport = clip});
        }
        else
        {
            file_.text.clear();
            appendCells(file_, caption);
            file_.text.resize(std::min(std::size(file_.text), static_cast<std::size_t>(fileSpace / Cell)));
            Label(window, file_, fileX, titleY, Muted);
        }
    }

    if (size_.width >= wide)
    {
        Label(window, controls_, Right(right - fpsSpace, controls_), titleY, Gold);
    }

    if (size_.width >= fileX + fpsSpace)
    {
        rate_.text = fps_ == 0 ? "-- FPS" : std::format("{} FPS", fps_);
        Label(window, rate_, Right(right, rate_), titleY, Mint);
    }

    position_.text = std::format("Ln {}   Col {}   View {}-{}", document.caret().row + 1, document.caret().column + 1, top_ + 1,
                                 std::min(top_ + page(), document.lineCount()));
    const int timingX = Right(right, timing_);

    if (timingX > edge + (static_cast<int>(std::size(position_.text)) * Cell) + edge)
    {
        Label(window, position_, edge, statusY, Ink);
    }

    Label(window, timing_, std::max(edge, timingX), statusY, Mint);
}

auto View::appendCells(fungl::Text& line, std::string_view text) -> void
{
    if (IsPlainAscii(text))
    {
        std::ranges::replace_copy_if(text, std::back_inserter(line.text), [](unsigned char byte) { return byte < ' '; }, ' ');
        return;
    }

    while (!std::empty(text))
    {
        const auto cluster = TakeGrapheme(text).text;
        line.text += IsPlainAscii(cluster) ? std::max(' ', cluster.front()) : '?';
    }
}

auto View::drawComposition(fungl::Window& window, const Document& document, int y, fungl::Text& line) -> std::expected<void, fungl::Error>
{
    const auto [row, column] = document.caret();
    const auto start = std::max(left_, column);
    const auto end = std::min(left_ + columns_, column + preeditWidth_);

    if (start >= end)
    {
        // The preview can be entirely outside a narrow viewport.
        const auto first = column >= left_ ? left_ : left_ - preeditWidth_;
        appendCells(line, document.line({.row = row, .column = first}, columns_));
        return {};
    }

    std::string_view preview{preedit_};
    preview.remove_prefix(std::size(Document::prefix(preview, start - column)));
    appendCells(line, document.line({.row = row, .column = left_}, start - left_));
    appendCells(line, Document::prefix(preview, end - start));
    appendCells(line, document.line(document.caret(), left_ + columns_ - end));
    line.position = Point(Origin, y + TextInset);
    line.scale = Scale;
    const auto layout = line.layout();

    if (!layout)
    {
        return std::unexpected{layout.error()};
    }

    // Extend the selection through the editor's extra spacing between rows.
    const auto selectedStart = std::clamp(column + cursor_, start, end);
    const auto selectedEnd = std::clamp(column + cursor_ + selected_, start, end);

    for (const auto& rect : layout->selectionRects(selectedStart - left_, selectedEnd - left_))
    {
        Fill(window, static_cast<int>(rect.position.x), y, rect.size.width, Pitch, Selection);
    }

    const auto x = [&](std::size_t pos) { return static_cast<int>(layout->caretPosition({.column = pos - left_}).x); };
    Fill(window, x(start), y + Pitch - 2, x(end) - x(start), 2, Gold);
    return {};
}

auto View::fontLine(const Document& document, std::size_t row) -> std::expected<Row*, fungl::Error>
{
    if (!font_)
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Proportional layout needs a loaded font"}};
    }

    auto& line = lines_[row - top_];
    const auto source = document.line({.row = row}, std::string_view::npos);
    const bool preview = composing() && row == document.caret().row;

    if (!preview && !line.preview && !std::empty(line.stops) && line.content == source)
    {
        return &line;
    }

    line.stops.clear();
    line.bytes.clear();
    line.preview = preview;
    line.content = source;
    const auto split = preview ? std::size(document.line({.row = row}, document.caret().column)) : 0;

    if (preview)
    {
        line.content.insert(split, preedit_);
    }

    // Control characters remain in the document and occupy one visible space.
    std::ranges::replace_if(line.content, [](unsigned char byte) { return byte < ' '; }, ' ');
    // Font::layout measures without creating a texture for the entire row.
    const auto layout = font_->layout(line.content);

    if (!layout)
    {
        return std::unexpected{layout.error()};
    }

    line.stops.push_back(0);
    line.bytes.push_back(0);
    std::size_t offset{};
    const auto append = [&](std::string_view part)
    {
        while (!std::empty(part))
        {
            const auto cluster = TakeGrapheme(part);
            offset += cluster.codePoints;
            line.bytes.push_back(line.bytes.back() + std::size(cluster.text));
            line.stops.push_back(static_cast<int>(layout->caretPosition({.column = offset}).x));
        }
    };

    // Keep provisional graphemes separate until the IME commits them.
    append(source.substr(0, split));

    if (preview)
    {
        append(preedit_);
    }

    append(source.substr(split));
    return &line;
}

auto View::visibleText(Row& line) const -> void
{
    // Include a neighboring grapheme at each edge for kerning and overhang.
    // Use the full line's advances for placement, even far from the origin.
    const auto boundary = [&](int x) { return static_cast<std::size_t>(std::ranges::lower_bound(line.stops, x) - std::begin(line.stops)); };
    const auto left = boundary(scrollX_);
    const auto first = left - std::min(left, 2UZ);
    const auto last = std::min(boundary(scrollX_ + (static_cast<int>(columns_) * Cell)) + 1, std::size(line.stops) - 1);
    line.label.text.assign(line.content, line.bytes[first], line.bytes[last] - line.bytes[first]);
    line.label.position = Point(line.stops[first] - scrollX_, 1);
    line.label.color = Ink;
}

auto View::rowY(std::size_t row) const -> int
{
    return FirstRow + (static_cast<int>(row - top_) * Pitch);
}

auto View::xAt(const Row& line, std::size_t column) const -> int
{
    if (font_)
    {
        const auto x = line.stops[std::min(column, std::size(line.stops) - 1)];
        return Origin + std::clamp(x - scrollX_, -Cell, static_cast<int>(columns_) * Cell);
    }

    const auto clipped = std::clamp(column, left_, left_ + columns_);
    return column < left_ ? Origin - Cell : Origin + (static_cast<int>(clipped - left_) * Cell);
}

auto View::drawSelection(fungl::Window& window, const Document& document, std::size_t row) const -> void
{
    const auto [first, last] = document.selection();

    if (!document.selected() || row < first.row || row > last.row)
    {
        return;
    }

    const auto& line = lines_[row - top_];
    const auto end = row == last.row ? last.column : Document::width(document.line({.row = row}, std::string_view::npos));
    const int y = rowY(row);
    // The provisional string precedes a backwards selection until commit.
    const auto shift = composing() && row == first.row && document.caret() == first ? preeditWidth_ : 0;
    const int start = std::max(Origin, xAt(line, row == first.row ? first.column + shift : 0));
    const int finish = std::min(size_.width - Track, xAt(line, end + shift) + (row < last.row ? Cell : 0));

    if (finish > start)
    {
        Fill(window, start, y, finish - start, Pitch, Selection);
    }
}

auto View::drawFontLine(fungl::Window& window, const Document& document, std::size_t row) -> std::expected<void, fungl::Error>
{
    auto prepared = fontLine(document, row);

    if (!prepared)
    {
        return std::unexpected{std::move(prepared.error())};
    }

    auto& line = **prepared;
    const int y = rowY(row);
    drawSelection(window, document, row);

    if (row == document.caret().row && composing())
    {
        const auto column = document.caret().column;
        const auto x = [&](std::size_t offset) { return std::max(Origin, xAt(line, column + offset)); };
        const int start = x(cursor_);
        const int end = x(cursor_ + selected_);

        if (end > start)
        {
            Fill(window, start, y, end - start, Pitch, Selection);
        }

        if (x(preeditWidth_) > x(0))
        {
            Fill(window, x(0), y + Pitch - 2, x(preeditWidth_) - x(0), 2, Gold);
        }
    }

    visibleText(line);
    const fungl::Viewport clip{.position = Point(Origin, y), .size = {.width = static_cast<int>(columns_) * Cell, .height = Pitch}};
    window.draw(line.label, {.viewport = clip});
    return {};
}

auto View::draw(fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>
{
    // The input method needs the caret location even during the dark half of a blink.
    if (auto placed = updateTextInputArea(window, caretArea(document)); !placed)
    {
        return placed;
    }

    const auto caret = caretForFrame(document, std::chrono::steady_clock::now());
    window.clear(Paper);
    const int height = static_cast<int>(page()) * Pitch;
    Fill(window, Gutter, Header, 1, size_.height - Header - Footer, Rule);

    if (lastTop(document) > 0)
    {
        const auto bar = thumb(document);
        constexpr int width = 6;
        const int x = size_.width - ((Track + width) / 2);
        Fill(window, x, FirstRow, width, height, Rule);
        Fill(window, x, FirstRow + static_cast<int>(bar.offset), width, bar.height, Mint);
    }

    // Keep one reusable Text per screen row. Clip proportional text after layout.
    for (auto&& [row, number, data] : std::views::zip(std::views::iota(top_, std::max(top_, document.lineCount())), numbers_, lines_))
    {
        const int y = rowY(row);
        const bool active = row == document.caret().row;

        if (active)
        {
            Fill(window, 0, y, size_.width - Track, Pitch, Highlight);
            Fill(window, 0, y, 4, Pitch, Mint);
        }

        number.text = std::to_string(row + 1);
        Label(window, number, Right(Gutter - Margin, number), y + TextInset, active ? Mint : Muted);
        if (font_)
        {
            if (auto drawn = drawFontLine(window, document, row); !drawn)
            {
                return drawn;
            }
        }
        else
        {
            auto& line = data.label;
            line.text.clear();
            drawSelection(window, document, row);

            if (active && composing())
            {
                if (auto drawn = drawComposition(window, document, y, line); !drawn)
                {
                    return drawn;
                }
            }
            else
            {
                appendCells(line, document.line({.row = row, .column = left_}, columns_));
            }

            Label(window, line, Origin, y + TextInset, Ink);
        }

        if (active && caret)
        {
            const int x = static_cast<int>(caret->position.x);
            Fill(window, x - 2, y + 2, 2, Pitch - 4, Mint);
        }
    }

    drawBars(window, document);
    return {};
}

auto View::redraw(fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>
{
    if (auto resized = resize(window, document); !resized)
    {
        return resized;
    }

    if (auto drawn = draw(window, document); !drawn)
    {
        return drawn;
    }

    if (auto displayed = window.display(); !displayed)
    {
        return displayed;
    }

    countFrame();
    return {};
}

auto View::report(std::string_view operation, double cpu, double elapsed) -> void
{
    if (!std::empty(operation))
    {
        timing_.text = std::format("{}   {:.3f} ms CPU   {:.2f} ms incl. display", operation, cpu, elapsed);
    }

    countFrame();
}

auto View::countFrame() -> void
{
    ++frames_;
    constexpr double interval = 0.5;
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>{now - sampleStart_}.count();

    if (seconds >= interval)
    {
        fps_ = static_cast<int>(std::lround(frames_ / seconds));
        frames_ = 0;
        sampleStart_ = now;
    }
}
