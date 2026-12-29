#include "Test.h"

import std;
import fungl;

namespace
{
    static_assert(!std::is_copy_constructible_v<fungl::AssetLoader>);
    static_assert(!std::is_copy_assignable_v<fungl::AssetLoader>);

    [[nodiscard]] auto WaitForResult(fungl::AssetLoader& loader) -> std::expected<std::vector<std::byte>, fungl::Error>
    {
        auto result = loader.poll();
#ifndef __EMSCRIPTEN__
        using namespace std::chrono_literals;
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + 5s;

        while (result && !*result && Clock::now() < deadline)
        {
            std::this_thread::yield();
            result = loader.poll();
        }
#endif

        if (!result)
        {
            return std::unexpected{std::move(result.error())};
        }

        if (!*result)
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "No asset result before the deadline"}};
        }

        return std::move(**result);
    }

    class AssetLoader : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-asset-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            path_ = directory / u8"F\u00FCngl.bin";
        }

        auto TearDown() -> void override
        {
            if (!std::empty(path_))
            {
                std::error_code error;
                std::ignore = std::filesystem::remove(path_, error);
                EXPECT_FALSE(error) << error.message();
                EXPECT_TRUE(std::filesystem::remove(path_.parent_path()));
            }
        }

        auto write(std::string_view bytes) const -> void
        {
            std::ofstream file{path_, std::ios::binary};
            file << bytes;
            file.close();
            ASSERT_TRUE(file);
        }

        [[nodiscard]] auto path() const -> const std::filesystem::path&
        {
            return path_;
        }

    private:
        std::filesystem::path path_;
    };
}

UNIT_TEST_F(AssetLoader, DeliversBinaryBytesOnceAndRejectsOverlappingRequests)
{
    // Include embedded zeros and a partial final block.
    constexpr auto blockSize = 128UZ * 1024;
    const auto bytes = std::string(blockSize, '\0') + "\r\n\xff";
    ASSERT_NO_FATAL_FAILURE(write(bytes));
    auto loader = fungl::AssetLoader::create();
    ASSERT_TRUE(loader) << loader.error().message;
    EXPECT_FALSE(loader->pending());
    EXPECT_EQ(loader->poll(), std::nullopt);
    ASSERT_TRUE(loader->load(path()));
    EXPECT_TRUE(loader->pending());
    const auto overlap = loader->load({});
    ASSERT_FALSE(overlap);
    EXPECT_EQ(overlap.error().code, fungl::ErrorCode::InvalidOperation);

    const auto result = WaitForResult(*loader);
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_FALSE(loader->pending());
    EXPECT_EQ(loader->poll(), std::nullopt);
    EXPECT_TRUE(std::ranges::equal(*result, std::as_bytes(std::span{bytes})));
}

UNIT_TEST_F(AssetLoader, LoadsACustomShipPngForDecodingOnTheCallingThread)
{
    constexpr fungl::Size size{.width = 16, .height = 16};
    auto ship = fungl::Image::create(size, fungl::Pixel{.a = 0});
    ASSERT_TRUE(ship) << ship.error().message;
    ASSERT_TRUE(ship->setPixel(8, 6, {.g = 255}));
    const auto saved = ship->savePng(path());
    ASSERT_TRUE(saved) << saved.error().message;

    auto loader = fungl::AssetLoader::create();
    ASSERT_TRUE(loader) << loader.error().message;
    ASSERT_TRUE(loader->load(path()));
    const auto png = WaitForResult(*loader);
    ASSERT_TRUE(png) << png.error().message;
    const auto decoded = fungl::Image::create(*png);
    ASSERT_TRUE(decoded) << decoded.error().message;
    EXPECT_EQ(decoded->size(), size);
    EXPECT_TRUE(std::ranges::equal(decoded->pixels(), ship->pixels()));
}

UNIT_TEST_F(AssetLoader, ReportsReadFailureOnceAndRetriesTheSamePathWithAnEmptyFile)
{
    auto loader = fungl::AssetLoader::create();
    ASSERT_TRUE(loader) << loader.error().message;
    ASSERT_TRUE(loader->load(path()));
    const auto missing = WaitForResult(*loader);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, fungl::ErrorCode::AssetLoadFailed);
    EXPECT_FALSE(std::empty(missing.error().message));
    EXPECT_FALSE(loader->pending());
    EXPECT_EQ(loader->poll(), std::nullopt);

    ASSERT_NO_FATAL_FAILURE(write({}));
    ASSERT_TRUE(loader->load(path()));
    const auto retried = WaitForResult(*loader);
    ASSERT_TRUE(retried) << retried.error().message;
    EXPECT_TRUE(std::empty(*retried));
}

UNIT_TEST_F(AssetLoader, CancelsWithoutDeliveringStaleResultsAndAcceptsAnImmediateRetry)
{
    constexpr std::string_view ship{"ship"};
    ASSERT_NO_FATAL_FAILURE(write(ship));
    auto loader = fungl::AssetLoader::create();
    ASSERT_TRUE(loader) << loader.error().message;
    ASSERT_TRUE(loader->load({}));
    loader->cancel();
    EXPECT_FALSE(loader->pending());
    EXPECT_EQ(loader->poll(), std::nullopt);
    ASSERT_TRUE(loader->load(path()));
    const auto result = WaitForResult(*loader);
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_TRUE(std::ranges::equal(*result, std::as_bytes(std::span{ship})));
}

UNIT_TEST_F(AssetLoader, MovesAPendingRequestAndShutsDownTheReplacedWorker)
{
    ASSERT_NO_FATAL_FAILURE(write("ship"));
    auto original = fungl::AssetLoader::create();
    ASSERT_TRUE(original) << original.error().message;
    auto replacement = fungl::AssetLoader::create();
    ASSERT_TRUE(replacement) << replacement.error().message;
    ASSERT_TRUE(original->load(path()));
    ASSERT_TRUE(replacement->load({}));
    auto moved = std::move(*original);
    *replacement = std::move(moved);
    EXPECT_FALSE(original->pending());
    const auto load = original->load(path());
    ASSERT_FALSE(load);
    EXPECT_EQ(load.error().code, fungl::ErrorCode::InvalidOperation);
    const auto poll = original->poll();
    ASSERT_FALSE(poll);
    EXPECT_EQ(poll.error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_TRUE(replacement->pending());
    const auto result = WaitForResult(*replacement);
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(std::size(*result), 4UZ);

    // TearDown removes the file as soon as the loader goes out of scope.
    ASSERT_TRUE(replacement->load(path()));
    EXPECT_TRUE(replacement->pending());
}
