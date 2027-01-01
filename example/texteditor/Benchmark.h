#pragma once

#include "Input.h"

class Benchmark
{
public:
    struct Sample
    {
        double cpu;
        double elapsed;
    };

    Benchmark();
    [[nodiscard]] auto script(std::vector<Input::Action>& actions, bool suspended) const -> bool;
    [[nodiscard]] auto record(std::string_view operation, Sample sample) -> bool;

private:
    static constexpr std::size_t Warmup = 10;
    static constexpr std::size_t Samples = 40;
    static constexpr std::size_t Operations = 5;
    std::size_t frame_{};
    std::array<double, Samples> cpu_{};
    std::array<double, Samples> elapsed_{};
    std::array<Input::Action, Operations> actions_;
};
