#pragma once

import std;
import fungl;

class Document;

class View
{
public:
    explicit View(std::string name);
    [[nodiscard]] auto resize(const fungl::Window& window, const Document& document) -> std::expected<void, fungl::Error>;
    auto resize(fungl::Size size, const Document& document) -> void;
    auto reveal(const Document& document) -> void;
    auto scroll(const Document& document, float lines) -> void;
    auto movePage(Document& document, bool down) -> void;
    auto press(Document& document, fungl::Point point) -> void;
    [[nodiscard]] auto drag(const Document& document, float y) -> bool;
    auto release() -> void;
    [[nodiscard]] auto page() const -> std::size_t;
    auto draw(fungl::Window& window, const Document& document) -> void;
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

    std::string name_;
    fungl::Size size_{};
    std::size_t top_{};
    std::size_t left_{};
    std::size_t columns_{1};
    float remainder_{};
    std::optional<double> grabOffset_;
    std::vector<fungl::Text> lines_;
    std::vector<fungl::Text> numbers_;
    fungl::Text title_;
    fungl::Text file_;
    fungl::Text controls_;
    fungl::Text rate_;
    fungl::Text position_;
    fungl::Text timing_;
    std::chrono::steady_clock::time_point blink_;
    std::chrono::steady_clock::time_point sampleStart_;
    int frames_{};
    int fps_{};

    [[nodiscard]] auto lastTop(const Document& document) const -> std::size_t;
    [[nodiscard]] auto thumb(const Document& document) const -> Thumb;
    auto drawBars(fungl::Window& window, const Document& document) -> void;
    auto countFrame() -> void;
};
