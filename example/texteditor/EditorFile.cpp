#include "EditorFile.h"

#ifndef __EMSCRIPTEN__
#include "../common/FileDialog.h"
#endif

namespace
{
    [[nodiscard]] auto Failure(std::string message) -> std::unexpected<fungl::Error>
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = std::move(message)}};
    }
}

auto EditorFile::open(const std::filesystem::path& path) -> std::expected<Document, fungl::Error>
{
    std::error_code error;
    const auto bytes = std::filesystem::file_size(path, error);
    std::string text;

    if (error || bytes > text.max_size() || !std::in_range<std::streamsize>(bytes))
    {
        return Failure("Cannot open the input file");
    }

    std::ifstream file{path, std::ios::binary};
    text.resize(static_cast<std::size_t>(bytes));

    if (!file.read(std::data(text), static_cast<std::streamsize>(bytes)))
    {
        return Failure("Cannot read the input file");
    }

    return Document{text};
}

#ifndef __EMSCRIPTEN__
auto EditorFile::save(const std::filesystem::path& path, Document& document) -> std::expected<void, fungl::Error>
{
    const auto text = document.text();
    auto saved = FileDialog::save(path, std::as_bytes(std::span{text}));

    if (saved)
    {
        document.markSaved();
    }

    return saved;
}
#endif
