#pragma once

import std;
import fungl;
import fungl.scene;

namespace panel
{
    class InstrumentPanel;

    class Radar
    {
    public:
        explicit Radar(const fungl::Font* font = nullptr);
        [[nodiscard]] auto attach(fungl::scene::Scene& scene, fungl::scene::NodeId parent) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto update(fungl::scene::Scene& scene, const InstrumentPanel& instruments, float rasterScale)
            -> std::expected<void, fungl::Error>;

    private:
        struct Contact
        {
            fungl::scene::NodeId course;
            fungl::scene::NodeId marker;
            fungl::scene::NodeId name;
            fungl::Text label;

            [[nodiscard]] auto style(fungl::scene::Scene& scene, bool selected, float rasterScale) -> std::expected<void, fungl::Error>;
        };

        [[nodiscard]] auto setRange(fungl::scene::Scene& scene, int range) -> std::expected<void, fungl::Error>;

        fungl::scene::NodeId overlay_;
        std::array<fungl::scene::NodeId, 3> distances_;
        fungl::scene::NodeId sweep_;
        fungl::scene::NodeId ownship_;
        int range_{};
        std::vector<Contact> contacts_;
        std::vector<fungl::scene::TransformEdit> transforms_;
        std::vector<fungl::Bounds> occupied_;
    };
}
