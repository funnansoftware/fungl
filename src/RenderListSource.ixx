export module fungl:render_list_source;

import std;
import :drawable;
import :render_list;

export namespace fungl
{
    template <typename T>
    concept RenderListSource = !Drawable<T> && requires(const T& source) {
        { source.renderList() } -> std::same_as<const RenderList&>;
    };
}
