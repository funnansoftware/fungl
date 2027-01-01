#pragma once

import std;
import fungl;

// A single native file dialog. A closed owner never receives a late selection.
class FileDialog
{
    struct Reply;

public:
    enum class Mode : std::uint8_t
    {
        Open,
        Save
    };

    // A successful empty result means the user canceled.
    using Result = std::expected<std::optional<std::filesystem::path>, fungl::Error>;

    class Completion
    {
    public:
        explicit operator bool() const noexcept;
        auto operator()(Result result) noexcept -> void;

    private:
        friend class FileDialog;
        std::weak_ptr<Reply> reply_;
    };

    FileDialog() = default;
    FileDialog(const FileDialog&) = delete;
    FileDialog(FileDialog&&) noexcept = default;
    auto operator=(const FileDialog&) -> FileDialog& = delete;
    auto operator=(FileDialog&&) noexcept -> FileDialog& = default;
    ~FileDialog() = default;

    // Replace a selected desktop file only after the complete write succeeds.
    [[nodiscard]] static auto save(const std::filesystem::path& path, std::span<const std::byte> bytes) -> std::expected<void, fungl::Error>;

    auto show(Mode mode, std::string description, std::string extension, const std::filesystem::path& suggested = {}) -> void;
    // Other adapters can deliver one result from any thread through this callback.
    // An empty callback means there is already a request in flight.
    [[nodiscard]] auto begin() -> Completion;
    [[nodiscard]] auto pending() const -> bool;
    [[nodiscard]] auto take() -> std::optional<Result>;

private:
    std::shared_ptr<Reply> reply_;
};
