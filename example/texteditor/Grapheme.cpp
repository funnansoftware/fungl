#include <utf8proc.h>

#include "Grapheme.h"

auto IsPlainAscii(std::string_view text) -> bool
{
    // CR followed by LF is a single grapheme even in ASCII.
    constexpr unsigned asciiLimit = 0x80;
    return std::ranges::all_of(text, [](unsigned char byte) { return byte < asciiLimit && byte != '\r'; });
}

auto TakeGrapheme(std::string_view& remaining) -> Grapheme
{
    const auto input = remaining;
    std::size_t count{};
    utf8proc_int32_t previous{};
    utf8proc_int32_t state{};

    while (!std::empty(remaining))
    {
        utf8proc_int32_t current{};
        const void* data = std::data(remaining);
        const auto bytes =
            utf8proc_iterate(static_cast<const utf8proc_uint8_t*>(data), static_cast<utf8proc_ssize_t>(std::size(remaining)), &current);

        if (bytes < 0)
        {
            // Preserve malformed bytes from a file and let the user delete each separately.
            if (count == 0)
            {
                remaining.remove_prefix(1);
                ++count;
            }

            break;
        }

        if (count != 0 && utf8proc_grapheme_break_stateful(previous, current, &state))
        {
            break;
        }

        remaining.remove_prefix(static_cast<std::size_t>(bytes));
        ++count;
        previous = current;
    }

    return {.text = input.substr(0, std::size(input) - std::size(remaining)), .codePoints = count};
}
