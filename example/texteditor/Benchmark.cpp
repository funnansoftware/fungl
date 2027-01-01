#include "Benchmark.h"

Benchmark::Benchmark()
{
    using Key = fungl::EventKeyboard::Key;
    // Scroll up through the pasted rows even if the input file was empty.
    const fungl::EventMouse scroll{.type = fungl::EventMouse::Type::WheelScrolled, .delta = {.y = 1}};
    actions_ = {std::string{"x"}, fungl::EventKeyboard{.key = Key::Backspace}, fungl::EventKeyboard{.key = Key::Delete},
                fungl::EventKeyboard{.key = Key::F2}, scroll};
}

auto Benchmark::script(std::vector<Input::Action>& actions, bool suspended) const -> bool
{
    // Ignore user edits in benchmark mode but still honor a close request.
    const auto closing = [](const Input::Action& action)
    {
        const auto* event = std::get_if<fungl::EventWindow>(&action);
        return event != nullptr && event->type == fungl::EventWindow::Type::Closed;
    };

    if (std::ranges::any_of(actions, closing))
    {
        actions.assign(1, fungl::EventWindow{.type = fungl::EventWindow::Type::Closed});
        return false;
    }

    actions.clear();

    if (!suspended && frame_ >= Warmup)
    {
        actions.push_back(actions_.at((frame_ - Warmup) / Samples));
    }

    return !suspended;
}

auto Benchmark::record(std::string_view operation, Sample sample) -> bool
{
    ++frame_;

    if (frame_ <= Warmup)
    {
        return false;
    }

    const auto index = (frame_ - Warmup - 1) % Samples;
    cpu_[index] = sample.cpu;
    elapsed_[index] = sample.elapsed;

    if (index + 1 != Samples)
    {
        return false;
    }

    std::ranges::sort(cpu_);
    std::ranges::sort(elapsed_);
    constexpr auto median = [](const auto& times) { return std::midpoint(times[(Samples / 2) - 1], times[Samples / 2]); };
    constexpr auto percentile = 0.95;
    constexpr auto p95 = static_cast<std::size_t>(Samples * percentile) - 1;
    std::cout << std::format("{:10}  {:2} frames   CPU {:.3f} / {:.3f} ms    incl. display {:.3f} / {:.3f} ms\n", operation, Samples, median(cpu_),
                             cpu_[p95], median(elapsed_), elapsed_[p95]);
    return frame_ == Warmup + (Samples * std::size(actions_));
}
