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
    controls_.text = "F2  Paste 1,000 lines";
    timing_.text = "Type, paste or scroll to measure";
}

auto View::loadFont(const std::filesystem::path& path) -> std::expected<void, fungl::Error>
{
    if (path.empty())
    {
        glyph_.reset();
        return {};
    }

    auto font = fungl::Font::create(path, Cell);

    if (!font)
    {
        return std::unexpected{std::move(font.error())};
    }

    glyph_.emplace(*font);
    glyph_->color = Ink;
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

auto View::caretArea(const Document& document) const -> std::optional<fungl::Viewport>
{
    const auto [row, column] = document.caret();
    const auto caret = column + cursor_;

    if (!focused_ || row < top_ || row - top_ >= page() || caret < left_ || caret - left_ >= columns_)
    {
        return std::nullopt;
    }

    const int x = Origin + (static_cast<int>(caret - left_) * Cell);
    const int y = FirstRow + (static_cast<int>(row - top_) * Pitch);

    if (x >= size_.width - Track || y + Pitch > size_.height - Footer)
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
    lines_.resize(static_cast<std::size_t>(std::max(1, height / Pitch)));
    numbers_.resize(page());
    const auto columns = static_cast<std::size_t>(std::max(1, (size.width - Origin - Track) / Cell));

    if (columns > columns_)
    {
        left_ -= std::min(left_, columns - columns_);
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
    left_ = follow(left_, columns_, document.caret().column + cursor_);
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

auto View::movePage(Document& document, bool down) -> void
{
    const auto [row, column] = document.caret();
    const auto from = std::clamp(row, top_, top_ + page() - 1);
    top_ = down ? std::min(top_ + page(), lastTop(document)) : top_ - std::min(top_, page());
    document.moveTo({.row = down ? from + page() : from - std::min(from, page()), .column = column});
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

    const auto column = std::round(std::max(0.0F, point.x - Origin) / Cell);
    document.moveTo({.row = top_ + static_cast<std::size_t>(y / Pitch), .column = left_ + static_cast<std::size_t>(column)});
    reveal(document);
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
        file_.text = std::format("{}   {} lines", name_, document.lineCount());
        file_.text.resize(std::min(std::size(file_.text), static_cast<std::size_t>(fileSpace / Cell)));
        Label(window, file_, fileX, titleY, Muted);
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
        line.text += text;
        return;
    }

    // Give the bitmap layout one character per cell, even when a font draws the cluster separately.
    while (!std::empty(text))
    {
        const auto cluster = TakeGrapheme(text).text;

        if (IsPlainAscii(cluster))
        {
            line.text += cluster;
        }
        else if (glyph_ && std::size(cluster) > 1)
        {
            glyphs_.push_back({.column = std::size(line.text), .text = cluster});
            line.text += ' ';
        }
        else
        {
            line.text += '?';
        }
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
        constexpr fungl::Color selection{.r = 0.24F, .g = 0.38F, .b = 0.51F};
        Fill(window, static_cast<int>(rect.position.x), y, rect.size.width, Pitch, selection);
    }

    const auto x = [&](std::size_t pos) { return static_cast<int>(layout->caretPosition({.column = pos - left_}).x); };
    Fill(window, x(start), y + Pitch - 2, x(end) - x(start), 2, Gold);
    return {};
}

auto View::drawLine(fungl::Window& window, fungl::Text& line, int y) -> void
{
    if (glyph_)
    {
        for (const auto& [column, text] : glyphs_)
        {
            // A font may draw several glyphs for one cluster. Keep them inside their cell.
            const auto position = Point(Origin + (static_cast<int>(column) * Cell), y);
            glyph_->text = text;
            window.draw(*glyph_, {.viewport = fungl::Viewport{.position = position, .size = {.width = Cell, .height = Pitch - TextInset}}});
        }
    }

    Label(window, line, Origin, y, Ink);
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

    // Keep one reusable Text per screen row. Only visible columns reach the renderer.
    for (auto&& [row, number, line] : std::views::zip(std::views::iota(top_, std::max(top_, document.lineCount())), numbers_, lines_))
    {
        const int y = FirstRow + (static_cast<int>(row - top_) * Pitch);
        const bool active = row == document.caret().row;

        if (active)
        {
            Fill(window, 0, y, size_.width - Track, Pitch, Highlight);
            Fill(window, 0, y, 4, Pitch, Mint);
        }

        number.text = std::to_string(row + 1);
        Label(window, number, Right(Gutter - Margin, number), y + TextInset, active ? Mint : Muted);
        line.text.clear();
        glyphs_.clear();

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

        drawLine(window, line, y + TextInset);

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
