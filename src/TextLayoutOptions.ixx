export module fungl:text_layout_options;

export import :text_alignment;
export import :text_wrap;

export namespace fungl
{
    struct TextLayoutOptions
    {
        // Width before scaling. Zero keeps the natural width and only explicit line breaks.
        int width{};
        TextWrap wrap{TextWrap::Word};
        TextAlignment alignment{TextAlignment::Left};

        constexpr auto operator==(const TextLayoutOptions&) const noexcept -> bool = default;
    };
}
