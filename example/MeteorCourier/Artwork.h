#pragma once

import std;
import fungl;

// Each row is 16 pixels. Stacking frames vertically gives each sprite a
// simple source rectangle and lets all the moving objects share one upload.
namespace art
{
    constexpr std::string_view colors = ".KNVLSWBCMRPYOHDATF";
    constexpr std::array<fungl::Pixel, std::size(colors)> palette{{
        {0, 0, 0, 0},    {27, 22, 52},   {47, 47, 95},    {94, 82, 164},   {147, 144, 222}, {190, 203, 247}, {255, 250, 236},
        {44, 109, 218},  {54, 223, 255}, {146, 255, 220}, {255, 78, 107},  {165, 45, 94},   {255, 213, 84},  {255, 126, 64},
        {255, 177, 165}, {83, 53, 98},   {145, 88, 132},  {213, 133, 136}, {255, 197, 154},
    }};

    [[nodiscard]] inline auto image(std::string_view rows) -> std::expected<fungl::Image, fungl::Error>
    {
        std::vector<fungl::Pixel> pixels;
        pixels.reserve(std::size(rows));

        for (char letter : rows)
        {
            pixels.push_back(palette[colors.find(letter)]);
        }

        return fungl::Image::create({16, static_cast<int>(std::size(rows) / 16)}, pixels);
    }

    constexpr fungl::TextureRect meteor{0, 0, 16, 16};
    constexpr fungl::TextureRect crystal{0, 16, 16, 16};
    constexpr fungl::TextureRect heart{0, 32, 16, 16};
    constexpr fungl::TextureRect flame{0, 48, 8, 8};
    constexpr fungl::TextureRect longFlame{8, 48, 8, 8};

    [[nodiscard]] inline auto spriteSheet() -> std::expected<fungl::Texture, fungl::Error>
    {
        constexpr std::string_view rows =
            "......KKKK......"
            "...KKKFFFFKK...."
            "..KFTTTTTTTFK..."
            "..KTTADDDTTAAK.."
            ".KFTADDDDATTAK.."
            "KFTTADDDTAAADDK."
            "KFTTAATTAAADDDAK"
            "KTATAAAAATTAAADK"
            "KAADDAAATDDADDDK"
            "KTDDATAADDDADDK."
            ".KATAAAADDAADDK."
            ".KAAAADDTAADDDK."
            "..KADDDDADDDKK.."
            "...KKADDDDDK...."
            ".....KKKKKK....."
            "................"

            ".......MM......."
            "......MWCM......"
            ".....MWWCCM....."
            "....MWWMCCBM...."
            "...MWWMMCCBBM..."
            "..MWWMMMCCBBBM.."
            ".MWWMMMMCCBBBBM."
            ".WWWWWWMMMMCCCC."
            "..MCCCCCBBBBBV.."
            "...MCCCCBBBBV..."
            "....MCCCBVVV...."
            ".....MCCBVV....."
            "......MCBV......"
            ".......CB......."
            "................"
            "................"

            "................"
            "..KKKK....KKKK.."
            ".KHHHRK..KHHHRK."
            "KHWWRRRKKRRRRRRK"
            "KHWRRRRRRRRRRRPK"
            "KHRRRRRRRRRRRRPK"
            "KRRRRRRRRRRRRPPK"
            ".KRRRRRRRRRRPPK."
            "..KRRRRRRRRPPK.."
            "...KRRRRRRPPK..."
            "....KRRRRPPK...."
            ".....KRRPPK....."
            "......KPPK......"
            ".......KK......."
            "................"
            "................"

            ".OYYYYO..OYYYYO."
            ".OYWWYO..OYWWYO."
            "..OYYO...OYWWYO."
            "..OYYO....OYYO.."
            "...OO.....OYYO.."
            "..........OYYO.."
            "...........OO..."
            "...........RR...";
        static_assert(std::size(rows) == 16 * 56 && rows.find_first_not_of(colors) == std::string_view::npos);
        auto sheet = image(rows);

        if (!sheet)
        {
            return std::unexpected{std::move(sheet.error())};
        }

        return fungl::Texture::create(*sheet);
    }
}

[[nodiscard]] inline auto makeRocket() -> std::expected<fungl::Image, fungl::Error>
{
    constexpr std::string_view rows =
        ".......WW......."
        ".......WS......."
        "......WWSS......"
        "......WRRS......"
        ".....WWSSSS....."
        ".....WCCCCS....."
        "....WWCMMBSL...."
        "....WWCBBBSL...."
        "...WWSSCCSSLW..."
        "..RWWWWSSSSSWR.."
        "..RWWWWRRSSSSR.."
        ".RRWWSWRRSWSSRR."
        ".RWSSNSSSSNSSWR."
        "RWSS.NVLLVN.SSWR"
        "RS...NOYYON...SR"
        "R..............R";
    static_assert(std::size(rows) == 16 * 16 && rows.find_first_not_of(art::colors) == std::string_view::npos);
    return art::image(rows);
}
