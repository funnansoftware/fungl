#include <SDL3/SDL_dialog.h>

#include "FileDialog.h"

namespace
{
    [[nodiscard]] auto Failure(std::string message) -> std::unexpected<fungl::Error>
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = std::move(message)}};
    }

    // SDL may retain the filter until it calls back, including on another thread.
    struct Request
    {
        FileDialog::Completion done;
        std::string description;
        std::string extension;
        std::string suggested;
        SDL_DialogFileFilter filter{};
    };

    [[nodiscard]] auto Selection(const char* const* files) -> FileDialog::Result
    {
        if (files == nullptr)
        {
            return Failure(SDL_GetError());
        }

        if (*files == nullptr)
        {
            return std::nullopt;
        }

        const std::string_view bytes{*files};
        return std::filesystem::path{std::u8string{std::begin(bytes), std::end(bytes)}};
    }

    auto SDLCALL Selected(void* data, const char* const* files, int /*filter*/) noexcept -> void
    {
        const std::unique_ptr<Request> request{static_cast<Request*>(data)};

        try
        {
            request->done(Selection(files));
        }
        catch (...)
        {
            request->done(Failure({}));
        }
    }
}

struct FileDialog::Reply
{
    Result result;
    std::atomic_flag claimed;
    std::atomic_bool ready;
};

auto FileDialog::begin() -> Completion
{
    if (pending())
    {
        return {};
    }

    reply_ = std::make_shared<Reply>();
    Completion done;
    done.reply_ = reply_;
    return done;
}

FileDialog::Completion::operator bool() const noexcept
{
    return !reply_.expired();
}

auto FileDialog::Completion::operator()(Result result) noexcept -> void
{
    const auto reply = reply_.lock();

    if (!reply || reply->claimed.test_and_set())
    {
        return;
    }

    // One producer publishes the fully copied path before waking the main thread.
    reply->result = std::move(result);
    reply->ready.store(true);

    try
    {
        std::ignore = fungl::Window::wakeEventLoop();
    }
    catch (...)
    {
        // Keep the result available to the next timed wait.
        return;
    }
}

auto FileDialog::show(Mode mode, std::string description, std::string extension, const std::filesystem::path& suggested) -> void
{
    auto done = begin();

    if (!done)
    {
        return;
    }

    auto request = std::make_unique<Request>();
    request->done = done;
    request->description = std::move(description);
    request->extension = std::move(extension);
    request->filter = {.name = request->description.c_str(), .pattern = request->extension.c_str()};

    try
    {
        const auto bytes = suggested.u8string();
        request->suggested.assign(std::begin(bytes), std::end(bytes));
    }
    catch (const std::system_error& error)
    {
        request->done(Failure(error.what()));
        return;
    }

    const auto* location = std::empty(request->suggested) ? nullptr : request->suggested.c_str();
    auto* data = request.release();

    if (mode == Mode::Open)
    {
        SDL_ShowOpenFileDialog(Selected, data, nullptr, &data->filter, 1, location, false);
    }
    else
    {
        SDL_ShowSaveFileDialog(Selected, data, nullptr, &data->filter, 1, location);
    }
}

auto FileDialog::pending() const -> bool
{
    return reply_ != nullptr;
}

auto FileDialog::take() -> std::optional<Result>
{
    if (!reply_ || !reply_->ready.load())
    {
        return std::nullopt;
    }

    auto reply = std::move(reply_);
    return std::move(reply->result);
}

auto FileDialog::save(const std::filesystem::path& path, std::span<const std::byte> bytes) -> std::expected<void, fungl::Error>
{
    // Stage beside the destination so a failed write cannot truncate the original.
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    const bool exists = status.type() != std::filesystem::file_type::not_found;

    if (exists && (error || !std::filesystem::is_regular_file(status)))
    {
        return Failure("Choose a regular file for saving");
    }

    if (!std::in_range<std::streamsize>(std::size(bytes)))
    {
        return Failure("The selected file is too large");
    }

    auto temporary = path;
    temporary += std::format(".{}.tmp", std::chrono::steady_clock::now().time_since_epoch().count());
    std::ofstream file{temporary, std::ios::binary | std::ios::noreplace};

    if (!file)
    {
        return Failure("Cannot create a temporary file");
    }

    error.clear();

    if (exists)
    {
        std::filesystem::permissions(temporary, status.permissions(), error);
    }

    if (!error && !std::empty(bytes))
    {
        const void* data = std::data(bytes);
        file.write(static_cast<const char*>(data), static_cast<std::streamsize>(std::size(bytes)));
    }

    file.close();

    if (file && !error)
    {
        std::filesystem::rename(temporary, path, error);

        if (!error)
        {
            return {};
        }
    }

    std::ignore = std::filesystem::remove(temporary, error);
    return Failure("Cannot replace the destination file");
}
