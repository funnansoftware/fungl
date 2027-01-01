#include "Test.h"

#include "../example/pixelpainter/Artwork.h"
#include "../example/pixelpainter/Painter.h"
#include "../example/pixelpainter/PngDialog.h"

namespace
{
    class PngFiles : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-png-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            path_ = directory / u8"F\u00FCngl.png";
            auto image = MakeRocket();
            ASSERT_TRUE(image);
            painter_ = std::make_unique<Painter>(std::move(*image));
        }

        auto TearDown() -> void override
        {
            if (!std::empty(path_))
            {
                std::error_code error;
                std::ignore = std::filesystem::remove_all(path_.parent_path(), error);
                EXPECT_FALSE(error) << error.message();
            }
        }

        [[nodiscard]] auto path() const -> const std::filesystem::path&
        {
            return path_;
        }

        [[nodiscard]] auto model() -> Painter&
        {
            return *painter_;
        }

    private:
        std::filesystem::path path_;
        std::unique_ptr<Painter> painter_;
    };
}

UNIT_TEST_F(PngFiles, SaveAsAndOpenPreserveAlphaAndOneUndoRestoresTheCanvas)
{
    auto& painter = model();
    const auto original = painter.image;
    painter.dialog = FileDialog::Mode::Save;
    PngDialog::complete(painter, path());
    EXPECT_FALSE(painter.dialog);
    EXPECT_EQ(painter.status, "SAVED");
    ASSERT_TRUE(std::filesystem::exists(path()));
    painter.clear();
    painter.dirty.reset();
    const auto empty = painter.image;
    painter.dialog = FileDialog::Mode::Open;
    PngDialog::complete(painter, path());
    EXPECT_FALSE(painter.dialog);
    EXPECT_EQ(painter.status, "OPENED");
    EXPECT_TRUE(painter.dirty);
    EXPECT_TRUE(std::ranges::equal(painter.image.pixels(), original.pixels()));
    painter.undo();
    EXPECT_TRUE(std::ranges::equal(painter.image.pixels(), empty.pixels()));
}

UNIT_TEST_F(PngFiles, UnreadableAndWrongSizedArtworkLeaveTheCanvasUntouched)
{
    auto& painter = model();
    const auto original = painter.image;
    painter.dialog = FileDialog::Mode::Open;
    PngDialog::complete(painter, path());
    EXPECT_EQ(painter.status, "OPEN ERROR");
    auto wrongSize = fungl::Image::create({.width = 1, .height = 1});
    ASSERT_TRUE(wrongSize);
    ASSERT_TRUE(wrongSize->savePng(path()));
    painter.dialog = FileDialog::Mode::Open;
    PngDialog::complete(painter, path());
    EXPECT_EQ(painter.status, "OPEN ERROR");
    EXPECT_TRUE(std::ranges::equal(painter.image.pixels(), original.pixels()));
    EXPECT_TRUE(std::empty(painter.history));
    EXPECT_FALSE(painter.dirty);
}

UNIT_TEST_F(PngFiles, CancelAndFailureAreAnnouncedOnceWithoutExporting)
{
    auto& painter = model();
    std::vector<std::string> notices;
    painter.announce = [&](std::string text) { notices.push_back(std::move(text)); };
    painter.dialog = FileDialog::Mode::Save;
    PngDialog::complete(painter, std::nullopt);
    EXPECT_EQ(painter.status, "CANCELED");
    PngDialog::complete(painter, path());
    EXPECT_FALSE(std::filesystem::exists(path()));
    painter.dialog = FileDialog::Mode::Save;
    PngDialog::complete(painter, path() / "missing.png");
    EXPECT_EQ(painter.status, "SAVE ERROR");
    EXPECT_EQ(notices, (std::vector<std::string>{"Save canceled", "PNG save failed"}));
}
