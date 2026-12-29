export module fungl:sprite_frame;

import std;
import :texture_rect;

export namespace fungl
{
    struct SpriteFrame
    {
        TextureRect source{};
        std::chrono::nanoseconds duration{};
    };
}
