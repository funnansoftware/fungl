#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#else
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#endif

#include "LayoutStorage.h"

#ifdef __EMSCRIPTEN__
// clang-format off
EM_JS(int, ReadPanelLayout, (const char* key, char* buffer, int capacity), {
    try {
        const text = localStorage.getItem(UTF8ToString(key));
        if (text === null) return 0;
        if (!text.length || text.length >= capacity || lengthBytesUTF8(text) >= capacity) return -1;
        return stringToUTF8(text, buffer, capacity);
    } catch {
        return -1;
    }
});

EM_JS(int, WritePanelLayout, (const char* key, const char* text), {
    try {
        localStorage.setItem(UTF8ToString(key), UTF8ToString(text));
        return 1;
    } catch {
        return 0;
    }
});
// clang-format on
#endif

namespace panel
{
    namespace
    {
        constexpr std::size_t MaxBytes = 512;

        [[nodiscard]] auto StorageError(std::string message) -> std::unexpected<fungl::Error>
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = std::move(message)}};
        }

#ifdef __EMSCRIPTEN__
        constexpr auto StorageKey = "fungl.instrumentpanel.layout";
#else
        [[nodiscard]] auto LayoutPath() -> std::expected<std::filesystem::path, fungl::Error>
        {
            const std::unique_ptr<char, decltype(&SDL_free)> directory{SDL_GetPrefPath("funnansoftware", "instrumentpanel"), SDL_free};

            if (!directory)
            {
                return StorageError(std::format("Could not locate Instrument Panel preferences ({})", SDL_GetError()));
            }

            const std::string_view bytes{directory.get()};

            try
            {
                return std::filesystem::path{std::u8string{std::begin(bytes), std::end(bytes)}} / "layout.txt";
            }
            catch (const std::system_error& error)
            {
                return StorageError(error.what());
            }
        }
#endif
    }

#ifdef __EMSCRIPTEN__
    auto LoadLayout() -> std::expected<LayoutSettings, fungl::Error>
    {
        std::array<char, MaxBytes + 1> buffer{};
        const int count = ReadPanelLayout(StorageKey, std::data(buffer), static_cast<int>(std::size(buffer)));

        if (count < 0)
        {
            return StorageError("Could not read the Instrument Panel layout from browser storage");
        }

        if (count == 0)
        {
            return LayoutSettings{};
        }

        return LayoutSettings::parse({std::data(buffer), static_cast<std::size_t>(count)});
    }

    auto SaveLayout(const LayoutSettings& settings) -> std::expected<void, fungl::Error>
    {
        if (WritePanelLayout(StorageKey, settings.serialize().c_str()) == 0)
        {
            return StorageError("Could not save the Instrument Panel layout in browser storage");
        }

        return {};
    }
#else
    auto LoadLayout() -> std::expected<LayoutSettings, fungl::Error>
    {
        return LayoutPath().and_then(LoadLayoutFile);
    }

    auto SaveLayout(const LayoutSettings& settings) -> std::expected<void, fungl::Error>
    {
        return LayoutPath().and_then([&](const std::filesystem::path& path) { return SaveLayoutFile(path, settings); });
    }

    auto LoadLayoutFile(const std::filesystem::path& path) -> std::expected<LayoutSettings, fungl::Error>
    {
        std::error_code error;
        const auto status = std::filesystem::status(path, error);

        if (status.type() == std::filesystem::file_type::not_found)
        {
            return LayoutSettings{};
        }

        if (error || !std::filesystem::is_regular_file(status))
        {
            return StorageError("Cannot open the Instrument Panel layout file");
        }

        std::ifstream file{path, std::ios::binary};
        std::array<char, MaxBytes + 1> buffer{};
        file.read(std::data(buffer), static_cast<std::streamsize>(std::size(buffer)));

        if (file.bad() || !file.eof())
        {
            return StorageError("Unreadable or oversized Instrument Panel layout file");
        }

        return LayoutSettings::parse({std::data(buffer), static_cast<std::size_t>(file.gcount())});
    }

    auto SaveLayoutFile(const std::filesystem::path& path, const LayoutSettings& settings) -> std::expected<void, fungl::Error>
    {
        // Publish only a complete file, even when two panels are open.
        auto temporary = path;
        temporary += std::format(".{}.tmp", std::chrono::steady_clock::now().time_since_epoch().count());
        std::ofstream file{temporary, std::ios::binary | std::ios::noreplace};

        if (!file)
        {
            return StorageError("Cannot create a temporary Instrument Panel layout file");
        }

        file << settings.serialize();
        file.close();
        std::error_code error;

        if (file)
        {
            std::filesystem::rename(temporary, path, error);

            if (!error)
            {
                return {};
            }
        }

        std::ignore = std::filesystem::remove(temporary, error);
        return StorageError("Could not save the Instrument Panel layout file");
    }
#endif
}
