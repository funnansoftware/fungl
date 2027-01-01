#pragma once

import std;
import fungl;

class Document;

class View
{
public:
    explicit View(std::string name);
    [[nodiscard]] auto loadFont(const std::filesystem::path& path) -> std::expected<void, fungl::Error>;
    auto compose(const Document& document, const fungl::EventTextEditing& update) -> void;
    [[nodiscard]] auto composing() const -> bool;
    [[nodiscard]] auto caretArea(const Document& document) -> std::optional<fungl::Viewport>;
    // Sample the blink once when drawing. Subtract presentation time before waiting.
    [[nodiscard]] auto caretForFrame(const Document& document, std::chrono::steady_clock::time_point now) -> std::optional<fungl::Viewport>;
    [[nodiscard]] auto waitTimeout(std::chrono::steady_clock::time_point now) const -> std::optional<std::chrono::milliseconds>;
    auto focus(bool focused) -> void;
    auto invalidateTextInputArea() -> void;
    [[nodiscard]] auto resize(const fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>;
    auto resize(fungl::Size size, const Document& document) -> void;
    auto reveal(const Document& document) -> void;
    auto scroll(const Document& document, float lines) -> void;
    auto movePage(Document& document, bool down, bool extend = false) -> void;
    auto press(Document& document, fungl::Point point) -> void;
    [[nodiscard]] auto drag(const Document& document, float y) -> bool;
    [[nodiscard]] auto select(Document& document, fungl::Point point) -> bool;
    auto notice(std::string message) -> void;
    auto setName(std::string name) -> void;
    auto release() -> void;
    [[nodiscard]] auto page() const -> std::size_t;
    [[nodiscard]] auto draw(fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto redraw(fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>;

    // Count a displayed frame. Keep the timings in milliseconds for the last frame with input.
    auto report(std::string_view operation, double cpu, double elapsed) -> void;

private:
    struct Thumb
    {
        int height;
        int travel;
        double offset;
    };

    struct Row
    {
        fungl::Text label;
        std::string content;
        // Byte and pixel offsets in the full proportional line at grapheme boundaries.
        std::vector<std::size_t> bytes;
        std::vector<int> stops;
        bool preview{};
    };

    std::string name_;
    fungl::Size size_{};
    std::size_t top_{};
    std::size_t left_{};
    std::size_t columns_{1};
    float remainder_{};
    std::optional<double> grabOffset_;
    std::string preedit_;
    std::size_t preeditWidth_{};
    std::size_t cursor_{};
    std::size_t selected_{};
    bool focused_{true};
    bool areaDirty_{true};
    std::optional<fungl::Viewport> lastCaret_;
    bool selecting_{};
    std::optional<fungl::Font> font_;
    int scrollX_{};
    std::vector<Row> lines_;
    std::vector<fungl::Text> numbers_;
    fungl::Text title_;
    fungl::Text file_;
    fungl::Text controls_;
    fungl::Text rate_;
    fungl::Text position_;
    fungl::Text timing_;
    std::optional<std::chrono::steady_clock::time_point> nextBlink_;
    bool caretLit_{};
    std::chrono::steady_clock::time_point sampleStart_;
    int frames_{};
    int fps_{};

    [[nodiscard]] auto lastTop(const Document& document) const -> std::size_t;
    [[nodiscard]] auto thumb(const Document& document) const -> Thumb;
    [[nodiscard]] auto updateTextInputArea(fungl::Window& window, const std::optional<fungl::Viewport>& caret) -> std::expected<void, fungl::Error>;
    static auto appendCells(fungl::Text& line, std::string_view text) -> void;
    [[nodiscard]] auto drawComposition(fungl::Window& window, const Document& document, int y, fungl::Text& line)
        -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto fontLine(const Document& document, std::size_t row) -> std::expected<Row*, fungl::Error>;
    auto visibleText(Row& line) const -> void;
    [[nodiscard]] auto drawFontLine(fungl::Window& window, const Document& document, std::size_t row) -> std::expected<void, fungl::Error>;
    auto drawSelection(fungl::Window& window, const Document& document, std::size_t row) const -> void;
    [[nodiscard]] auto rowY(std::size_t row) const -> int;
    [[nodiscard]] auto xAt(const Row& line, std::size_t column) const -> int;
    auto hit(Document& document, fungl::Point point, bool extend) -> void;
    auto drawBars(fungl::Window& window, const Document& document) -> void;
    auto countFrame() -> void;
};
