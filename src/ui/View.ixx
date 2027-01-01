export module fungl.ui:view;

import std;
import fungl;

export extern "C++" namespace fungl::ui
{
    struct View
    {
        Size size;
        ViewMapping mapping;
        float pixelDensity{1};
        float scale{1};

        [[nodiscard]] static auto fromWindow(const Window& window) -> std::expected<View, Error>;
    };
}
