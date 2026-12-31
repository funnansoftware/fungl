#include "LayoutSettings.h"

namespace panel
{
    namespace
    {
        [[nodiscard]] auto Describe(const Placement& placement) -> std::string
        {
            if (placement.dock == Dock::Free)
            {
                return std::format("free {} {} {}", placement.fraction.x, placement.fraction.y, placement.scale);
            }

            return placement.dock == Dock::First ? "first" : "second";
        }

        [[nodiscard]] auto ReadFraction(std::istream& input, float& value, float minimum = 0) -> bool
        {
            std::string token;

            if (!(input >> token))
            {
                return false;
            }

            const auto* end = std::to_address(std::end(token));
            const auto result = std::from_chars(std::data(token), end, value);
            return std::to_underlying(result.ec) == 0 && result.ptr == end && value >= minimum && value <= 1;
        }

        [[nodiscard]] auto ReadPlacement(std::istream& input, std::string_view name, Placement& placement) -> bool
        {
            std::string portal;
            std::string dock;

            if (!(input >> portal >> dock) || portal != name)
            {
                return false;
            }

            if (dock == "first" || dock == "second")
            {
                placement = {.dock = dock == "first" ? Dock::First : Dock::Second};
                return true;
            }

            placement.dock = Dock::Free;
            return dock == "free" && ReadFraction(input, placement.fraction.x) && ReadFraction(input, placement.fraction.y)
                   && ReadFraction(input, placement.scale, Placement::MinimumScale);
        }
    }

    auto LayoutSettings::serialize() const -> std::string
    {
        const auto& [radar, flight] = placements;
        return std::format("instrumentpanel 1\nradar {}\nflight {}\nfront {}\n", Describe(radar), Describe(flight),
                           front == Portal::Radar ? "radar" : "flight");
    }

    auto LayoutSettings::parse(std::string_view text) -> std::expected<LayoutSettings, fungl::Error>
    {
        std::istringstream input{std::string{text}};
        input.imbue(std::locale::classic());
        std::string name;
        std::string version;

        if (!(input >> name >> version) || name != "instrumentpanel" || version != "1")
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Unknown Instrument Panel layout format"}};
        }

        LayoutSettings settings;
        auto& [radar, flight] = settings.placements;

        if (!ReadPlacement(input, "radar", radar) || !ReadPlacement(input, "flight", flight)
            || (radar.dock != Dock::Free && radar.dock == flight.dock))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Invalid portal placement"}};
        }

        std::string label;
        std::string frontName;
        std::string extra;

        if (!(input >> label >> frontName) || label != "front" || (frontName != "radar" && frontName != "flight") || input >> extra)
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Invalid portal order"}};
        }

        settings.front = frontName == "radar" ? Portal::Radar : Portal::Flight;
        return settings;
    }
}
