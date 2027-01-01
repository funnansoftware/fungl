#include "Simulation.h"

auto Simulation::state() const noexcept -> const Flight&
{
    return game_.state();
}

auto Simulation::loseFocus() -> void
{
    pending_.clear();

    if (state().phase == Flight::Phase::Flying)
    {
        game_.pause();
        clock_.pause();
    }
}

auto Simulation::suspend() -> void
{
    loseFocus();
    suspended_ = true;
}

auto Simulation::resume() -> void
{
    if (std::exchange(suspended_, false))
    {
        resetElapsed_ = true;
    }
}

auto Simulation::suspended() const noexcept -> bool
{
    return suspended_;
}

auto Simulation::applyCommands(const Actions& actions, bool stepping) -> void
{
    if (actions.pause)
    {
        pending_.push_back(Command::Pause);
    }

    if (actions.start)
    {
        pending_.push_back(Command::Start);
    }

    if (!stepping)
    {
        return;
    }

    for (const auto command : pending_)
    {
        if (command == Command::Pause)
        {
            game_.pause();
        }
        else
        {
            game_.start();
        }
    }

    pending_.clear();
}

auto Simulation::advance(std::chrono::nanoseconds elapsed, const Actions& actions, bool loading) -> FlightEvents
{
    using enum Flight::Phase;

    if (suspended_)
    {
        return {};
    }

    if (std::exchange(resetElapsed_, false))
    {
        elapsed = {};
    }

    // A stopped clock has no next step. Resume immediately, without charging the last paused frame.
    if (clock_.paused())
    {
        if (actions.start || (actions.pause && state().phase == Paused))
        {
            game_.start();
            clock_.resume();
        }

        return {};
    }

    // If the next step pauses the game, freeze at the last displayed fraction.
    auto next = clock_;
    const auto frame = next.advance(elapsed);

    // Keep animating the title while the browser stages a file. Remember one
    // launch request, even if the key is released before the read finishes.
    if (loading)
    {
        if (actions.start && !std::ranges::contains(pending_, Command::Start))
        {
            pending_.push_back(Command::Start);
        }
    }
    else
    {
        applyCommands(actions, frame.steps > 0);
    }

    if (state().phase == Paused)
    {
        clock_.pause();
        return {};
    }

    clock_ = next;
    interpolation_ = frame.interpolation;
    FlightEvents events;
    const auto seconds = clock_.step().count();

    for (int step = 0; step < frame.steps; ++step)
    {
        ++steps_;
        previousShip_ = state().ship;
        previousBank_ = state().bank;
        const auto changes = game_.update(static_cast<float>(seconds), actions.move);
        events.pickups += changes.pickups;
        events.hit = events.hit || changes.hit;

        if (state().phase == Wrecked || state().phase == Delivered)
        {
            clock_.pause();
            clock_.reset();
            interpolation_ = 0;
            break;
        }
    }

    return events;
}

auto Simulation::animationTime() const noexcept -> std::chrono::nanoseconds
{
    return std::chrono::round<std::chrono::nanoseconds>(clock_.step() * (static_cast<double>(steps_) + interpolation_));
}

auto Simulation::renderState() -> const Flight&
{
    using enum Flight::Phase;

    if ((state().phase != Flying && state().phase != Paused) || state().elapsed == 0)
    {
        return state();
    }

    // Keep collisions and scoring on the fixed state. Reuse the drawing copy's body storage.
    rendered_ = state();
    const auto fraction = static_cast<float>(interpolation_);
    rendered_.ship = fungl::Lerp(previousShip_, state().ship, fraction);
    rendered_.bank = std::lerp(previousBank_, state().bank, fraction);

    // Each surviving body moved at constant speed for the last step, even if its index changed.
    const auto remaining = static_cast<float>((1 - interpolation_) * clock_.step().count());

    for (auto& body : rendered_.bodies)
    {
        body.position.y -= body.speed * remaining;
    }

    return rendered_;
}
