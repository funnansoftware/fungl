#pragma once

import fungl;

namespace test
{
    auto ExpectColor(const fungl::Color& actual, const fungl::Color& expected) -> void;
    auto ExpectVertex(const fungl::Vertex& actual, const fungl::Vertex& expected) -> void;
}
