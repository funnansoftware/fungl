#pragma once

import std;
import fungl;
import fungl.ui;

struct Stroke
{
    std::variant<fungl::EventMouse, fungl::EventTouch> press;
    fungl::ui::InputSuspension suspension;
};
