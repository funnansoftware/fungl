export module fungl.vector:gradient_stop;

import fungl;

export extern "C++" namespace fungl::vector
{
    struct GradientStop
    {
        // Ordered offsets in [0, 1]. Equal offsets make a sharp transition.
        float offset{};
        Color color;
    };
}
