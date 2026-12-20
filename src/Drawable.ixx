export module fungl:drawable;

import std;

export namespace fungl
{
    class DrawList;

    template <typename T>
    concept Drawable = requires(const T& object, DrawList& list) {
        { object.draw(list) } -> std::same_as<void>;
    };
}
