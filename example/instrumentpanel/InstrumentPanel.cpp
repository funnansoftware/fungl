#include "InstrumentPanel.h"

#include "PanelLayout.h"
#include "Track.h"

namespace panel
{
    namespace
    {
        using Key = fungl::EventKeyboard::Key;
        constexpr float BankLimit = 45;
        constexpr float PitchLimit = 20;

        [[nodiscard]] auto Pick(fungl::Point world, const InstrumentPanel& instruments) -> std::optional<std::size_t>
        {
            constexpr float hitRadius = 16;
            const auto range = static_cast<float>(instruments.range());
            float closest = hitRadius * range / PanelLayout::Radius;
            std::optional<std::size_t> hit;

            for (const auto& [i, track] : std::views::zip(std::views::iota(0UZ), Traffic()))
            {
                const auto position = track.position(instruments.time());
                const float distance = fungl::Distance(position, world);

                if (distance <= closest && fungl::Length(position) <= range)
                {
                    hit = i;
                    closest = distance;
                }
            }

            return hit;
        }
    }

    auto InstrumentPanel::advance(float seconds) -> void
    {
        if (!paused_)
        {
            time_ += seconds;
        }
    }

    auto InstrumentPanel::flight() const -> Flight
    {
        constexpr Flight initial{.pitch = 4, .bank = 12, .heading = 72, .speed = 242, .altitude = 8240};
        constexpr float pitchRate = 0.32F;
        constexpr float rollRate = 0.21F;
        constexpr float turnRate = 0.105F;
        constexpr float pitchTravel = 7;
        constexpr float bankTravel = 16;
        constexpr float courseTravel = 47;
        constexpr float speedTravel = 18;
        constexpr float altitudeTravel = 620;
        const auto pitch = std::sin(time_ * pitchRate);
        const auto turn = std::sin(time_ * turnRate);
        return {.pitch = attitude_ ? attitude_->y : initial.pitch + (pitchTravel * pitch),
                .bank = attitude_ ? attitude_->x : (initial.bank * std::cos(time_ * rollRate)) + (bankTravel * std::sin(time_ * rollRate)),
                .heading = initial.heading + (courseTravel * turn),
                .speed = initial.speed - (speedTravel * pitch),
                .altitude = initial.altitude + (altitudeTravel * turn)};
    }

    auto InstrumentPanel::key(Key key) -> void
    {
        constexpr float step = 2;
        const auto current = flight();
        fungl::Point manual{.x = current.bank, .y = current.pitch};

        switch (key)
        {
            case Key::Space:
                paused_ = !paused_;
                return;
            case Key::R:
                *this = {};
                return;
            case Key::Equals:
            case Key::NumpadPlus:
                rangeIndex_ -= rangeIndex_ > 0 ? 1UZ : 0UZ;
                return;
            case Key::Minus:
            case Key::NumpadMinus:
                rangeIndex_ = std::min(rangeIndex_ + 1, std::size(PanelLayout::Ranges) - 1);
                return;
            case Key::A:
                dragging_ = false;
                attitude_ = attitude_ ? std::nullopt : std::optional{manual};
                return;
            case Key::Left:
                manual.x -= step;
                break;
            case Key::Right:
                manual.x += step;
                break;
            case Key::Up:
                manual.y += step;
                break;
            case Key::Down:
                manual.y -= step;
                break;
            default:
                return;
        }

        attitude_ = fungl::Point{.x = std::clamp(manual.x, -BankLimit, BankLimit), .y = std::clamp(manual.y, -PitchLimit, PitchLimit)};
    }

    auto InstrumentPanel::press(fungl::Point point, fungl::Size size) -> void
    {
        release();
        const PanelLayout layout{size};
        const fungl::ViewMapping root{size};
        const auto local = root.nested(layout.dashboard).toLocal(point, size);

        if (!local)
        {
            return;
        }

        if (layout.pauseButton().contains(*local))
        {
            key(Key::Space);
        }
        else if (layout.resetButton().contains(*local))
        {
            key(Key::R);
        }
        else if (layout.autoButton().contains(*local))
        {
            key(Key::A);
        }
        else if (const auto contact = root.nested(layout.radar(static_cast<float>(range()))).toLocal(point, size))
        {
            selected_ = Pick(*contact, *this);
        }
        else if (root.nested(layout.flight()).toLocal(point, size))
        {
            dragging_ = true;
            drag(point, size);
        }
        else
        {
            for (const auto i : std::views::iota(0UZ, std::size(PanelLayout::Ranges)))
            {
                if (layout.rangeButton(i).contains(*local))
                {
                    rangeIndex_ = i;
                }
            }
        }
    }

    auto InstrumentPanel::drag(fungl::Point point, fungl::Size size) -> void
    {
        if (!dragging_)
        {
            return;
        }

        if (const auto local = fungl::ViewMapping{size}.nested(PanelLayout{size}.flight()).toLocal(point, size))
        {
            const auto offset = *local - PanelLayout::Center;
            attitude_ = fungl::Point{.x = BankLimit * offset.x / PanelLayout::Center.x, .y = -PitchLimit * offset.y / PanelLayout::Center.y};
        }
    }

    auto InstrumentPanel::release() -> void
    {
        dragging_ = false;
    }

    auto InstrumentPanel::wheel(fungl::Point point, fungl::Size size, float delta) -> void
    {
        const auto radar = PanelLayout{size}.radar(static_cast<float>(range()));

        if (delta != 0 && fungl::ViewMapping{size}.nested(radar).toLocal(point, size))
        {
            key(delta > 0 ? Key::Equals : Key::Minus);
        }
    }

    auto InstrumentPanel::range() const -> int
    {
        return PanelLayout::Ranges[rangeIndex_];
    }

    auto InstrumentPanel::time() const -> float
    {
        return time_;
    }

    auto InstrumentPanel::paused() const -> bool
    {
        return paused_;
    }

    auto InstrumentPanel::automatic() const -> bool
    {
        return !attitude_;
    }

    auto InstrumentPanel::selected() const -> std::optional<std::size_t>
    {
        return selected_;
    }
}
