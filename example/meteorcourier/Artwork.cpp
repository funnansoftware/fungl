#include "Artwork.h"

namespace
{
    constexpr std::string_view Colors = ".KNVLSWBCMRPYOHDATF";
    constexpr std::array<fungl::Pixel, std::size(Colors)> Palette{{
        {.r = 0, .g = 0, .b = 0, .a = 0}, {.r = 27, .g = 22, .b = 52},    {.r = 47, .g = 47, .b = 95},    {.r = 94, .g = 82, .b = 164},
        {.r = 147, .g = 144, .b = 222},   {.r = 190, .g = 203, .b = 247}, {.r = 255, .g = 250, .b = 236}, {.r = 44, .g = 109, .b = 218},
        {.r = 54, .g = 223, .b = 255},    {.r = 146, .g = 255, .b = 220}, {.r = 255, .g = 78, .b = 107},  {.r = 165, .g = 45, .b = 94},
        {.r = 255, .g = 213, .b = 84},    {.r = 255, .g = 126, .b = 64},  {.r = 255, .g = 177, .b = 165}, {.r = 83, .g = 53, .b = 98},
        {.r = 145, .g = 88, .b = 132},    {.r = 213, .g = 133, .b = 136}, {.r = 255, .g = 197, .b = 154},
    }};

    [[nodiscard]] auto Image(std::string_view rows) -> std::expected<fungl::Image, fungl::Error>
    {
        std::vector<fungl::Pixel> pixels;
        pixels.reserve(std::size(rows));

        for (const char letter : rows)
        {
            pixels.push_back(Palette.at(Colors.find(letter)));
        }

        return fungl::Image::create({.width = art::TileSize, .height = static_cast<int>(std::size(rows) / art::TileSize)}, pixels);
    }
}

// Each row is 16 pixels. Stacking frames vertically gives each sprite a
// simple source rectangle and lets all the moving objects share one upload.
auto art::SpriteSheet() -> std::expected<fungl::Texture, fungl::Error>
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
    constexpr std::size_t sheetHeight = 56;
    static_assert(std::size(rows) == TileSize * sheetHeight && rows.find_first_not_of(Colors) == std::string_view::npos);
    auto sheet = Image(rows);

    if (!sheet)
    {
        return std::unexpected{std::move(sheet.error())};
    }

    return fungl::Texture::create(*sheet);
}

auto art::Rocket() -> std::expected<fungl::Image, fungl::Error>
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
    static_assert(std::size(rows) == static_cast<std::size_t>(TileSize) * TileSize && rows.find_first_not_of(Colors) == std::string_view::npos);
    return Image(rows);
}
