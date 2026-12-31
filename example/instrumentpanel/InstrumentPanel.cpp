#include "InstrumentPanel.h"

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

    InstrumentPanel::InstrumentPanel(LayoutSettings settings) : settings_{settings}
    {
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
            case Key::Escape:
                cancel();
                return;
            case Key::Home:
                cancel();
                settings_.placements = Tiled;
                return;
            case Key::Tab:
                cancel();
                settings_.front = Other(settings_.front);
                return;
            case Key::Space:
                paused_ = !paused_;
                return;
            case Key::R:
                *this = {};
                return;
            case Key::Equals:
            case Key::NumpadPlus:
                settings_.front = Portal::Radar;
                rangeIndex_ -= rangeIndex_ > 0 ? 1UZ : 0UZ;
                return;
            case Key::Minus:
            case Key::NumpadMinus:
                settings_.front = Portal::Radar;
                rangeIndex_ = std::min(rangeIndex_ + 1, std::size(PanelLayout::Ranges) - 1);
                return;
            case Key::A:
                settings_.front = Portal::Flight;
                steering_ = false;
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

        settings_.front = Portal::Flight;
        attitude_ = fungl::Point{.x = std::clamp(manual.x, -BankLimit, BankLimit), .y = std::clamp(manual.y, -PitchLimit, PitchLimit)};
    }

    auto InstrumentPanel::layout(fungl::Size size) const -> PanelLayout
    {
        return PanelLayout{size, drag_ && drag_->preview ? *drag_->preview : settings_.placements};
    }

    auto InstrumentPanel::settings() const -> const LayoutSettings&
    {
        return settings_;
    }

    auto InstrumentPanel::focus() const -> Portal
    {
        return drag_ ? drag_->portal : settings_.front;
    }

    auto InstrumentPanel::dropTarget() const -> std::optional<Dock>
    {
        if (drag_ && drag_->kind == PortalDrag::Kind::Move && drag_->preview)
        {
            return (*drag_->preview)[std::to_underlying(drag_->portal)].dock;
        }

        return std::nullopt;
    }

    auto InstrumentPanel::press(fungl::Point point, fungl::Size size) -> void
    {
        cancel();
        const auto view = layout(size);
        const auto local = fungl::ViewMapping{size}.nested(view.dashboard).toLocal(point, size);

        if (!local)
        {
            return;
        }

        if (view.pauseButton().contains(*local))
        {
            key(Key::Space);
        }
        else if (view.resetButton().contains(*local))
        {
            key(Key::R);
        }
        else if (view.tileButton().contains(*local))
        {
            key(Key::Home);
        }
        else if (const auto portal = view.hit(*local, settings_.front))
        {
            pressPortal(*portal, point, size, view, *local);

            if (!drag_)
            {
                settings_.front = *portal;
            }
        }
    }

    auto InstrumentPanel::pressPortal(Portal portal, fungl::Point point, fungl::Size size, const PanelLayout& view, fungl::Point local) -> void
    {
        const fungl::ViewMapping root{size};
        const auto position = root.nested(view.frame(portal)).toLocal(point, size);

        if (!position)
        {
            return;
        }

        if (position->y < 0)
        {
            if (portal == Portal::Flight && PanelLayout::autoButton().contains(*position))
            {
                key(Key::A);
                return;
            }

            if (portal == Portal::Radar)
            {
                for (const auto i : std::views::iota(0UZ, std::size(PanelLayout::Ranges)))
                {
                    if (PanelLayout::rangeButton(i).contains(*position))
                    {
                        rangeIndex_ = i;
                        return;
                    }
                }
            }

            drag_ = PortalDrag{.kind = PortalDrag::Kind::Move, .portal = portal, .start = local, .preview = std::nullopt};
            return;
        }

        constexpr auto grip = PanelLayout::FrameSize - fungl::Point{.x = PanelLayout::Grip, .y = PanelLayout::Grip + PanelLayout::Bar};

        if (position->x >= grip.x && position->y >= grip.y)
        {
            drag_ = PortalDrag{.kind = PortalDrag::Kind::Resize, .portal = portal, .start = local, .preview = std::nullopt};
        }
        else if (portal == Portal::Radar)
        {
            if (const auto contact = root.nested(view.radar(static_cast<float>(range()))).toLocal(point, size))
            {
                selected_ = Pick(*contact, *this);
            }
        }
        else if (root.nested(view.flight()).toLocal(point, size))
        {
            steering_ = true;
            drag(point, size);
        }
    }

    auto InstrumentPanel::drag(fungl::Point point, fungl::Size size) -> void
    {
        if (drag_)
        {
            // Captured motion can extend past the frame or window.
            const PanelLayout initial{size, settings_.placements};

            if (const auto inverse = initial.dashboard.transform.inverse())
            {
                drag_->update(initial, inverse->apply(point));
            }
        }
        else if (steering_)
        {
            if (const auto local = fungl::ViewMapping{size}.nested(layout(size).flight()).toLocal(point, size))
            {
                const auto offset = *local - PanelLayout::Center;
                attitude_ = fungl::Point{.x = BankLimit * offset.x / PanelLayout::Center.x, .y = -PitchLimit * offset.y / PanelLayout::Center.y};
            }
        }
    }

    auto InstrumentPanel::release() -> void
    {
        if (drag_)
        {
            settings_.front = drag_->portal;

            if (drag_->preview)
            {
                settings_.placements = *drag_->preview;
            }
        }

        cancel();
    }

    auto InstrumentPanel::cancel() -> void
    {
        drag_.reset();
        steering_ = false;
    }

    auto InstrumentPanel::wheel(fungl::Point point, fungl::Size size, float delta) -> void
    {
        const auto view = layout(size);
        const fungl::ViewMapping root{size};
        const auto local = root.nested(view.dashboard).toLocal(point, size);

        if (delta != 0 && local && view.hit(*local, settings_.front) == Portal::Radar
            && root.nested(view.radar(static_cast<float>(range()))).toLocal(point, size))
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
