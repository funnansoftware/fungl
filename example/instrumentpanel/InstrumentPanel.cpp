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
        auto result = dashboard_.draw(target, size, density, *this);

        if (!result)
        {
            cancel();
        }

        return result;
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
                gesture_.reset();
                settings_.placements = Tiled;
                return;
            case Key::P:
                settings_.front = Other(settings_.front);
                return;
            case Key::Space:
                paused_ = !paused_;
                return;
            case Key::R:
                gesture_.reset();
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
                gesture_.reset();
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
        return PanelLayout{size, gesture_ && gesture_->drag && gesture_->drag->preview ? *gesture_->drag->preview : settings_.placements};
    }

    auto InstrumentPanel::settings() const -> const LayoutSettings&
    {
        return settings_;
    }

    auto InstrumentPanel::front() const -> Portal
    {
        return gesture_ && gesture_->drag ? gesture_->drag->portal : settings_.front;
    }

    auto InstrumentPanel::focused() const -> PanelControl
    {
        return dashboard_.control(dashboard_.interaction().focused);
    }

    auto InstrumentPanel::state(PanelControl control) const -> State
    {
        if (control == PanelControl::None)
        {
            return {};
        }

        const auto state = dashboard_.interaction();
        return {.hovered = dashboard_.control(state.hovered) == control,
                .pressed = state.armed && dashboard_.control(state.pressed) == control,
                .focused = dashboard_.control(state.focused) == control};
    }

    auto InstrumentPanel::dropTarget() const -> std::optional<Dock>
    {
        if (gesture_ && gesture_->drag && gesture_->drag->kind == PortalDrag::Kind::Move && gesture_->drag->preview)
        {
            const auto& drag = *gesture_->drag;
            return (*drag.preview)[std::to_underlying(drag.portal)].dock;
        }

        return std::nullopt;
    }

    auto InstrumentPanel::pressPortal(PanelInput::Pointer source, const fungl::scene::Pick& hit, fungl::Size size, fungl::Point point) -> void
    {
        const auto portal = dashboard_.portal(hit.id);
        const auto local = hit.local;
        const fungl::ViewMapping root{size};
        const auto view = layout(size);
        constexpr auto grip = PanelLayout::FrameSize - fungl::Point{.x = PanelLayout::Grip, .y = PanelLayout::Grip + PanelLayout::Bar};
        const bool resize = local.x >= grip.x && local.y >= grip.y;

        if (resize || local.y < 0)
        {
            if (const auto start = root.nested(view.dashboard).toLocal(point, size))
            {
                const PortalDrag drag{
                    .kind = resize ? PortalDrag::Kind::Resize : PortalDrag::Kind::Move, .portal = portal, .start = *start, .preview = std::nullopt};
                gesture_.emplace(PanelInput{.owner = source, .suspension = dashboard_.suspend(), .drag = drag});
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
            auto& gesture = gesture_.emplace(PanelInput{.owner = source, .suspension = dashboard_.suspend(), .drag = std::nullopt});
            drag(gesture, point, size);
        }
    }

    auto InstrumentPanel::drag(PanelInput& gesture, fungl::Point point, fungl::Size size) -> void
    {
        if (gesture.drag)
        {
            // Captured motion can extend past the frame or window.
            const PanelLayout initial{size, settings_.placements};

            if (const auto inverse = initial.dashboard.transform.inverse())
            {
                gesture.drag->update(initial, inverse->apply(point));
            }
        }
        else if (const auto local = fungl::ViewMapping{size}.nested(layout(size).flight()).toLocal(point, size))
        {
            const auto offset = *local - PanelLayout::Center;
            attitude_ = fungl::Point{.x = BankLimit * offset.x / PanelLayout::Center.x, .y = -PitchLimit * offset.y / PanelLayout::Center.y};
        }
    }

    auto InstrumentPanel::release() -> void
    {
        if (gesture_ && gesture_->drag)
        {
            const auto& drag = *gesture_->drag;
            settings_.front = drag.portal;

            if (drag.preview)
            {
                settings_.placements = *drag.preview;
            }
        }

        gesture_.reset();
    }

    auto InstrumentPanel::cancel() -> void
    {
        gesture_.reset();
        dashboard_.cancel();
    }

    auto InstrumentPanel::rangeIndex() const -> std::size_t
    {
        return rangeIndex_;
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
