export module fungl.ui:layout;

import std;
import :row;
import :column;
import :grid;

export extern "C++" namespace fungl::ui
{
    using Layout = std::variant<Row, Column, Grid>;
}
