#include "Test.h"

import std;
import fungl;

namespace
{
    static_assert(std::copyable<fungl::Texture>);
    static_assert(!std::default_initializable<fungl::Texture>);

    class Texture : public ::testing::Test
    {
    protected:
        std::expected<fungl::Image, fungl::Error> image_{fungl::Image::create({65, 2}, fungl::Pixel{255, 128, 0})};

    private:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(image_) << image_.error().message;
        }
    };
}

UNIT_TEST_F(Texture, RejectsMovedFromImagesBeforeInitializingVideo)
{
    const auto copy = std::move(*image_);
    EXPECT_EQ(copy.size().width, 65);
    const auto texture = fungl::Texture::create(*image_);
    ASSERT_FALSE(texture);
    EXPECT_EQ(texture.error().code, fungl::ErrorCode::InvalidImage);
}

#ifndef __EMSCRIPTEN__
GPU_TEST_F(Texture, RejectsOversizedTexturesAndAllowsAnotherUpload)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto oversized = fungl::Image::create(fungl::Size{16385, 1});
    ASSERT_TRUE(oversized) << oversized.error().message;
    const auto failed = fungl::Texture::create(*oversized);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::TextureCreationFailed);
    const auto valid = fungl::Texture::create(*image_);
    ASSERT_TRUE(valid) << valid.error().message;
}

GPU_TEST_F(Texture, SurvivesWindowReplacementAndRetainsItsUnpaddedSize)
{
    auto texture = fungl::Texture::create(*image_);
    ASSERT_TRUE(texture) << texture.error().message;
    EXPECT_EQ(texture->size().width, 65);
    EXPECT_EQ(texture->size().height, 2);

    for (int i = 0; i < 2; ++i)
    {
        auto window = fungl::Window::create();
        ASSERT_TRUE(window) << window.error().message;
        window->draw(fungl::Sprite{.texture = *texture});
        const auto result = window->display();
        ASSERT_TRUE(result) << result.error().message;
        window->close();
    }
}
#endif
