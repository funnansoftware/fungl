export module fungl.ui:paint_failure;

import std;
import fungl;
import :target;

export extern "C++" namespace fungl::ui
{
    struct PaintFailure
    {
        Target target;
        std::string name;
        Error error;
    };
}
