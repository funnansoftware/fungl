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

    InstrumentPanel::InstrumentPanel(LayoutSettings settings, const fungl::Font* font) : dashboard_{font}, settings_{settings}
    {
    }

    auto InstrumentPanel::draw(fungl::RenderTarget& target, fungl::Size size, float density) -> std::expected<void, fungl::Error>
    {
        return dashboard_.draw(target, size, density, *this);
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
            case Key::P:
                hovered_ = PanelControl::None;
                settings_.front = Other(settings_.front);
                return;
            case Key::Space:
                // A pointer already holding a button owns its activation.
                // Space can still pause during a portal drag.
                if (pressed_ == PanelControl::None)
                {
                    paused_ = !paused_;
                }

                return;
            case Key::R:
                cancel();
                settings_ = {};
                time_ = 0;
                paused_ = false;
                attitude_.reset();
                rangeIndex_ = 2;
                selected_ = 0;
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

    auto InstrumentPanel::front() const -> Portal
    {
        return drag_ ? drag_->portal : settings_.front;
    }

    auto InstrumentPanel::focused() const -> PanelControl
    {
        return focused_;
    }

    auto InstrumentPanel::state(PanelControl control) const -> PanelButton::State
    {
        if (control == PanelControl::None)
        {
            return {};
        }

        return {.hovered = hovered_ == control, .pressed = pressed_ == control && inside_, .focused = focused_ == control};
    }

    auto InstrumentPanel::focus(FocusMove move, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        if (move == FocusMove::Validate && focused_ == PanelControl::None)
        {
            return {};
        }

        auto target = dashboard_.focusTarget(size, *this, move);

        if (!target)
        {
            return std::unexpected{std::move(target.error())};
        }

        focused_ = *target;
        return {};
    }

    auto InstrumentPanel::pressFocused() -> void
    {
        pressed_ = focused_;
        inside_ = true;
    }

    auto InstrumentPanel::dropTarget() const -> std::optional<Dock>
    {
        if (drag_ && drag_->kind == PortalDrag::Kind::Move && drag_->preview)
        {
            return (*drag_->preview)[std::to_underlying(drag_->portal)].dock;
        }

        return std::nullopt;
    }

    auto InstrumentPanel::press(fungl::Point point, fungl::Size size) -> std::expected<void, fungl::Error>
    {
        cancel();
        auto hit = dashboard_.pick(point, size, *this);

        if (!hit)
        {
            return std::unexpected{std::move(hit.error())};
        }

        if (hit->frame)
        {
            pressPortal(*hit->frame, hit->local, size, point);
        }
        else
        {
            pressed_ = hit->control;
            inside_ = pressed_ != PanelControl::None;
        }

        return {};
    }

    auto InstrumentPanel::move(fungl::Point point, fungl::Size size, bool mouse) -> std::expected<void, fungl::Error>
    {
        if (drag_ || steering_)
        {
            drag(point, size);
            return {};
        }

        auto hit = dashboard_.pick(point, size, *this);

        if (!hit)
        {
            return std::unexpected{std::move(hit.error())};
        }

        hovered_ = mouse ? hit->control : PanelControl::None;

        // Mouse motion can change hover during a keyboard press. Only
        // pointer presses depend on staying over the original button.
        if (focused_ == PanelControl::None)
        {
            inside_ = pressed_ != PanelControl::None && pressed_ == hit->control;
        }

        return {};
    }

    auto InstrumentPanel::leave() -> void
    {
        hovered_ = PanelControl::None;

        if (focused_ == PanelControl::None)
        {
            inside_ = false;
        }
    }

    auto InstrumentPanel::activate(PanelControl control) -> void
    {
        switch (control)
        {
            case PanelControl::Tile:
                key(Key::Home);
                return;
            case PanelControl::Pause:
                key(Key::Space);
                return;
            case PanelControl::Reset:
                key(Key::R);
                return;
            case PanelControl::Automatic:
                key(Key::A);
                return;
            default:
                break;
        }

        for (const auto& [index, range] : std::views::zip(std::views::iota(0UZ), RangeControls))
        {
            if (control == range)
            {
                settings_.front = Portal::Radar;
                rangeIndex_ = index;
                return;
            }
        }
    }

    auto InstrumentPanel::pressPortal(Portal portal, fungl::Point local, fungl::Size size, fungl::Point point) -> void
    {
        const fungl::ViewMapping root{size};
        const auto view = layout(size);
        constexpr auto grip = PanelLayout::FrameSize - fungl::Point{.x = PanelLayout::Grip, .y = PanelLayout::Grip + PanelLayout::Bar};
        const bool resize = local.x >= grip.x && local.y >= grip.y;

        if (resize || local.y < 0)
        {
            if (const auto start = root.nested(view.dashboard).toLocal(point, size))
            {
                drag_ = PortalDrag{
                    .kind = resize ? PortalDrag::Kind::Resize : PortalDrag::Kind::Move, .portal = portal, .start = *start, .preview = std::nullopt};
            }

            return;
        }

        settings_.front = portal;

        if (portal == Portal::Radar)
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

        drag_.reset();
        steering_ = false;
        const auto control = std::exchange(pressed_, PanelControl::None);

        if (std::exchange(inside_, false))
        {
            activate(control);
        }
    }

    auto InstrumentPanel::cancel() -> void
    {
        drag_.reset();
        steering_ = false;
        focused_ = PanelControl::None;
        pressed_ = PanelControl::None;
        leave();
    }

    auto InstrumentPanel::wheel(fungl::Point point, fungl::Size size, float delta) -> std::expected<void, fungl::Error>
    {
        auto hit = dashboard_.pick(point, size, *this);

        if (!hit)
        {
            return std::unexpected{std::move(hit.error())};
        }

        if (delta != 0 && hit->frame == Portal::Radar
            && fungl::ViewMapping{size}.nested(layout(size).radar(static_cast<float>(range()))).toLocal(point, size))
        {
            key(delta > 0 ? Key::Equals : Key::Minus);
            return focus(FocusMove::Validate, size);
        }

        return {};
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
