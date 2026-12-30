#pragma once

import std;

struct Grapheme
{
    std::string_view text;
    std::size_t codePoints{};
};

// Consume one extended grapheme cluster from the front of a UTF-8 string.
[[nodiscard]] auto TakeGrapheme(std::string_view& remaining) -> Grapheme;
[[nodiscard]] auto IsPlainAscii(std::string_view text) -> bool;
