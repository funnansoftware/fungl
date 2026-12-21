#ifndef FUNGL_EXAMPLE_METEORCOURIER_BODY_H
#define FUNGL_EXAMPLE_METEORCOURIER_BODY_H

import fungl;

struct Body
{
    fungl::Point position{};
    float radius{};
    float speed{};
    float spin{};
    bool crystal{};
};

#endif
