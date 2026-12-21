#pragma once

import std;
import fungl;

struct Body
{
    fungl::Point position;
    float radius;
    float speed;
    float spin;
    bool crystal{};
};
