#include "Bridge.h"

#include "Platform.h"

namespace accessibility
{
    namespace ui = fungl::ui;

    namespace
    {
        // The AppKit and DOM role tables use these indices and state bits.
        using enum ui::Role;
        constexpr unsigned RadioButtonIndex = 5;
        static_assert(std::to_underlying(Label) == 0 && std::to_underlying(Button) == 1 && std::to_underlying(ToggleButton) == 2
                      && std::to_underlying(Group) == 3 && std::to_underlying(RadioGroup) == 4
                      && std::to_underlying(RadioButton) == RadioButtonIndex);
        using enum ui::AccessibleState;
        constexpr unsigned CheckedBit = 8;
        static_assert(std::to_underlying(Disabled) == 1 && std::to_underlying(Focused) == 2 && std::to_underlying(Checkable) == 4
                      && std::to_underlying(Checked) == CheckedBit);

        [[nodiscard]] auto State(const ui::AccessibleNode& node) -> unsigned
        {
            unsigned state{};

            for (auto flag : {Disabled, Focused, Checkable, Checked})
            {
                if (node.state.test(flag))
                {
                    state |= std::to_underlying(flag);
                }
            }

            return state;
        }
    }

    Bridge::Bridge(ui::Controls& controls) : controls_{controls}
    {
    }

    Bridge::~Bridge()
    {
        if (platform_ != nullptr)
        {
            Destroy(platform_);
        }
    }

    auto Bridge::attach(const fungl::Window& window) -> std::expected<void, fungl::Error>
    {
        if (!window.isOpen() || platform_ != nullptr)
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Expected an open, unattached window"}};
        }

#if defined(__EMSCRIPTEN__) || defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__)
#ifdef __EMSCRIPTEN__
        platform_ = Create(nullptr, this, enqueue);
        controls_.setTabPolicy(ui::TabPolicy::Leave);
#else
        platform_ = Create(window.cocoaWindow(), this, enqueue);
#endif

        if (platform_ == nullptr)
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::WindowOperationFailed, .message = "Cannot attach accessibility controls"}};
        }
#endif

        return {};
    }

    // Use stable, nonzero identifiers even while a portal temporarily covers a target.
    auto Bridge::identify(ui::Target target) -> unsigned
    {
        const auto found = std::ranges::find(targets_, target);

        if (found != std::end(targets_))
        {
            return static_cast<unsigned>(found - std::begin(targets_)) + 1;
        }

        targets_.push_back(target);
        return static_cast<unsigned>(std::size(targets_));
    }

    auto Bridge::publish(const ui::View& view) -> std::expected<void, fungl::Error>
    {
        if (platform_ == nullptr || view.size.width <= 0 || view.size.height <= 0)
        {
            return {};
        }

        auto snapshot = controls_.accessibility(view);

        if (!snapshot)
        {
            return std::unexpected{std::move(snapshot.error())};
        }

        // An animating instrument need not rebuild an unchanged host tree.
        if (publishedSize_ == view.size && published_ == *snapshot)
        {
            return {};
        }

        std::vector<Node> nodes;
        nodes.reserve(std::size(*snapshot));

        for (const auto& item : *snapshot)
        {
            const auto& box = item.bounds;
            nodes.push_back({.id = identify(item.target),
                             .parent = item.parent ? identify(*item.parent) : 0,
                             .role = std::to_underlying(item.role),
                             .state = State(item),
                             .name = item.name.c_str(),
                             .left = box.left,
                             .top = box.top,
                             .right = box.right,
                             .bottom = box.bottom});
        }

        Publish(platform_, std::data(nodes), static_cast<unsigned>(std::size(nodes)), static_cast<float>(view.size.width),
                static_cast<float>(view.size.height));
        published_ = std::move(*snapshot);
        publishedSize_ = view.size;
        return {};
    }

    // A callback can arrive during a draw or a blocking wait. Only dispatch
    // from the window loop, where the application can safely change the scene.
    auto Bridge::enqueue(void* owner, unsigned id, bool activate) noexcept -> void
    {
        auto& bridge = *static_cast<Bridge*>(owner);

        try
        {
            bridge.requests_.emplace_back(id, activate);

            if (auto result = fungl::Window::wakeEventLoop(); !result)
            {
                bridge.error_ = std::move(result.error());
            }
        }
        catch (...)
        {
            bridge.exception_ = std::current_exception();
        }
    }

    auto Bridge::pending() const -> bool
    {
        return !std::empty(requests_) || error_ || exception_;
    }

    auto Bridge::dispatch(const ui::View& view, const Apply& apply) -> std::expected<void, fungl::Error>
    {
        if (exception_)
        {
            std::rethrow_exception(std::exchange(exception_, {}));
        }

        if (error_)
        {
            return std::unexpected{std::move(*error_)};
        }

        // Focus changes can synchronously enqueue more requests.
        for (const auto& [id, activate] : std::exchange(requests_, {}))
        {
            // Republish the actual focus even when the requested target is no longer eligible.
            publishedSize_ = {};

            if (id == 0)
            {
                controls_.cancel();
                continue;
            }

            if (id > std::size(targets_) || view.size.width <= 0 || view.size.height <= 0)
            {
                continue;
            }

            const auto target = targets_[id - 1];

            if (!controls_.contains(target.id))
            {
                continue;
            }

            auto focused = controls_.focus(target, view);

            if (!focused)
            {
                return std::unexpected{std::move(focused.error())};
            }

            if (activate && *focused)
            {
                auto reply = controls_.activate(target, view);

                if (!reply)
                {
                    return std::unexpected{std::move(reply.error())};
                }

                if (reply->action)
                {
                    if (auto result = apply(*reply); !result)
                    {
                        return result;
                    }
                }
            }
        }

        return {};
    }

    auto Bridge::leave(ui::TabExit direction) -> void
    {
        if (platform_ != nullptr && direction != ui::TabExit::None)
        {
            Leave(platform_, direction == ui::TabExit::Backward);
        }
    }

    auto Bridge::announce(const std::string& message) -> void
    {
        if (platform_ != nullptr)
        {
            Announce(platform_, message.c_str());
        }
    }
}
