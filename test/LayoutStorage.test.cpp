#include "Test.h"

#include "../example/instrumentpanel/LayoutStorage.h"

namespace
{
    class LayoutStorage : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-layout-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            path_ = directory / u8"F\u00FCngl.txt";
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

    private:
        std::filesystem::path path_;
    };
}

UNIT_TEST_F(LayoutStorage, MissingFileUsesDefaultsAndSavingReplacesThePreviousLayout)
{
    EXPECT_EQ(panel::LoadLayoutFile(path()), panel::LayoutSettings{});
    EXPECT_FALSE(std::filesystem::exists(path()));
    constexpr panel::Placement floating{.fraction = {.x = 0.5F, .y = 1}, .scale = panel::Placement::MinimumScale};
    constexpr panel::LayoutSettings moved{.placements = {floating, panel::Tiled.back()}, .front = panel::Portal::Radar};

    for (const auto& settings : {moved, panel::LayoutSettings{}})
    {
        const auto saved = panel::SaveLayoutFile(path(), settings);
        ASSERT_TRUE(saved) << saved.error().message;
        EXPECT_EQ(panel::LoadLayoutFile(path()), settings);
    }
}

UNIT_TEST_F(LayoutStorage, RejectsCorruptAndOversizedFilesEvenWithAValidPrefix)
{
    constexpr std::size_t oversized = 513;
    auto padded = panel::LayoutSettings{}.serialize();
    padded.resize(oversized, ' ');

    for (const auto& text : {std::string{"corrupt"}, padded})
    {
        std::ofstream file{path(), std::ios::binary};
        file << text;
        file.close();
        ASSERT_TRUE(file);
        const auto loaded = panel::LoadLayoutFile(path());
        ASSERT_FALSE(loaded);
        EXPECT_EQ(loaded.error().code, fungl::ErrorCode::InvalidOperation);
    }
}

UNIT_TEST_F(LayoutStorage, InvalidPathsFailWithoutLeavingTemporaryFiles)
{
    const auto missingParent = panel::SaveLayoutFile(path() / "layout.txt", {});
    ASSERT_FALSE(missingParent);
    EXPECT_EQ(missingParent.error().code, fungl::ErrorCode::InvalidOperation);

    // The temporary file can be created but cannot replace a directory.
    ASSERT_TRUE(std::filesystem::create_directory(path()));
    const auto loaded = panel::LoadLayoutFile(path());
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, fungl::ErrorCode::InvalidOperation);
    const auto saved = panel::SaveLayoutFile(path(), {});
    ASSERT_FALSE(saved);
    EXPECT_EQ(saved.error().code, fungl::ErrorCode::InvalidOperation);
    ASSERT_TRUE(std::filesystem::is_directory(path()));
    ASSERT_TRUE(std::filesystem::remove(path()));
    EXPECT_TRUE(std::filesystem::is_empty(path().parent_path()));
}
