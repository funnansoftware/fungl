#ifndef FUNGL_TEST_H
#define FUNGL_TEST_H

#include <gtest/gtest.h>

#define UNIT_TEST(suite, name) TEST(UNIT_##suite, name)
#define GPU_TEST(suite, name) TEST(GPU_##suite, name)

// TEST_F uses the fixture type name as the suite name.
#define UNIT_TEST_F(fixture, name)  \
    using UNIT_##fixture = fixture; \
    TEST_F(UNIT_##fixture, name)

#define GPU_TEST_F(fixture, name)  \
    using GPU_##fixture = fixture; \
    TEST_F(GPU_##fixture, name)

#endif
