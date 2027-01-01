#pragma once

#include "Document.h"

import fungl;

struct EditorFile
{
    [[nodiscard]] static auto open(const std::filesystem::path& path) -> std::expected<Document, fungl::Error>;
#ifndef __EMSCRIPTEN__
    [[nodiscard]] static auto save(const std::filesystem::path& path, Document& document) -> std::expected<void, fungl::Error>;
#endif
};
