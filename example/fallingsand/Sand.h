#ifndef FUNGL_EXAMPLE_FALLINGSAND_SAND_H
#define FUNGL_EXAMPLE_FALLINGSAND_SAND_H

import std;
import fungl;

class Sand
{
public:
    static constexpr int EraseRadius = 8;

    explicit Sand(fungl::Image image);

    [[nodiscard]] auto image() const -> const fungl::Image&;
    [[nodiscard]] auto takeChanges() -> bool;
    auto pour(int x, int y) -> void;
    auto erase(int x, int y) -> void;
    auto clear() -> void;
    auto step() -> void;

private:
    fungl::Image image_;
    std::mt19937 random_;
    std::size_t grains_{};
    bool reverse_{};
    bool moving_{true};
    bool changed_{true};
};

#endif
