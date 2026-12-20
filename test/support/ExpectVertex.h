#ifndef FUNGL_TEST_SUPPORT_EXPECT_VERTEX_H
#define FUNGL_TEST_SUPPORT_EXPECT_VERTEX_H

#include <gtest/gtest.h>

import fungl;

namespace test
{
    inline auto expectColor(const fungl::Color& actual, const fungl::Color& expected) -> void
    {
        EXPECT_FLOAT_EQ(actual.r, expected.r);
        EXPECT_FLOAT_EQ(actual.g, expected.g);
        EXPECT_FLOAT_EQ(actual.b, expected.b);
        EXPECT_FLOAT_EQ(actual.a, expected.a);
    }

    inline auto expectVertex(const fungl::Vertex& actual, const fungl::Vertex& expected) -> void
    {
        EXPECT_FLOAT_EQ(actual.x, expected.x);
        EXPECT_FLOAT_EQ(actual.y, expected.y);
        expectColor(actual.color, expected.color);
    }
}

#endif
