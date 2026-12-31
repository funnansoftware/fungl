#pragma once

import std;
import fungl;
import fungl.scene;

#include "Flight.h"

namespace panel
{
    class FlightDisplay
    {
    public:
        [[nodiscard]] auto attach(fungl::scene::Scene& scene, fungl::scene::NodeId parent) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto update(fungl::scene::Scene& scene, const Flight& flight) -> std::expected<void, fungl::Error>;

    private:
        fungl::scene::NodeId horizon_;
        fungl::scene::NodeId ladder_;
        fungl::scene::NodeId pointer_;
        fungl::scene::NodeId readings_;
        std::optional<Flight> previous_;
    };
}
