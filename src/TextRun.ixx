export module fungl:text_run;

import std;
export import :text_mask;

namespace fungl::detail
{
    // The two triangles starting here use this mask instead of a solid fill.
    struct TextRun
    {
        std::size_t firstTriangle;
        std::shared_ptr<const TextMask> mask;
    };
}
