# Packaged assets and per-user settings

A launcher can start an application in any working directory. Resolve
bundled files from the application directory and give user preferences
a separate writable location. Use explicit file choices for documents.

## Load bundled files on desktop

1. Stage an assets directory beside the executable. The
   [desktop test target](../test/CMakeLists.txt) copies a
   [PNG and typeface](../test/assets/README.md) to
   `$<TARGET_FILE_DIR:fungl-tests>/fungl-test-assets` after linking. Use
   the same relative directory in the distributed package. In a macOS app
   bundle, place it under `Contents/Resources` for SDL's default lookup.
2. Link the application to `SDL3::SDL3` and include
   `<SDL3/SDL_filesystem.h>`. Call `SDL_GetBasePath()` on the main
   thread. SDL owns this UTF-8 string. Check for a null result and use
   `SDL_GetError()` to report the failure.
3. Convert the directory to a filesystem path and append known asset
   names. The [working test](../test/PackagedAssets.test.cpp) uses the
   following pattern after checking the directory.

```cpp
const std::string_view utf8{directory};
const auto assets = std::filesystem::path{std::u8string{std::begin(utf8), std::end(utf8)}} / "fungl-test-assets";

auto image = ReadAsset(assets / "FourPixels.png").and_then(
    [](const std::vector<char>& bytes) { return fungl::Image::create(std::as_bytes(std::span{bytes})); });
auto font = ReadAsset(assets / "FunglTest.ttf").and_then(
    [](const std::vector<char>& bytes) { return fungl::Font::create(std::as_bytes(std::span{bytes}), 32); });
```

`ReadAsset` reads a complete binary file and reports invalid sizes and
short reads through `std::expected`. Check both results before use. The
[image](../src/Image.cpp) owns the decoded pixels and the
[font](../src/Font.cpp) keeps a copy of its source bytes. A resource
archive can supply those same byte spans. For large files, use the
[asset loader](../src/AssetLoader.ixx) and decode the result on the
application thread.

## Save user settings

[Instrument Panel](../example/instrumentpanel/LayoutStorage.cpp) calls
`SDL_GetPrefPath("funnansoftware", "instrumentpanel")` to locate or create
a directory for the current user. Supply your own stable organization
and application names. Own the return value immediately.

```cpp
const std::unique_ptr<char, decltype(&SDL_free)> directory{
    SDL_GetPrefPath("funnansoftware", "instrumentpanel"), SDL_free};
```

Check for failure, convert `directory.get()` from UTF-8 as above and
append `"layout.txt"`. Write a new temporary file alongside the destination
and replace the old file only after successfully closing the new one.
Treat missing settings as first launch. Validate the data before
applying it and continue with defaults if preferences are unavailable.

[Pixel Painter](../example/pixelpainter/PngDialog.cpp) and
[Text Editor](../example/texteditor/EditorSession.cpp) use a shared
[desktop file dialog](../example/common/FileDialog.cpp) for files the
user chooses. Cancellation leaves the document and destination untouched.
The examples keep these policies outside the rendering library.

## Browser storage

For packaged resources, preload the assets directory into the virtual
filesystem at a known absolute path or fetch the bytes from the page's
origin. Use the same image and font factories. Browser preferences are
scoped to the origin. Instrument Panel uses `localStorage` and falls back
to a session-only layout when storage is unavailable. User-selected
documents go through the browser's file controls.

## Verify from another directory

From the repository root on macOS, build and run the test in an empty
directory. Substitute another native preset and executable path as needed.

```sh
cmake --build --preset arm64-macos-clang-debug --target fungl-tests
binary="$PWD/build/arm64-macos-clang-debug/test/fungl-tests"
work=$(mktemp -d)
(cd "$work" && "$binary" '--gtest_filter=UNIT_PackagedAssets.*')
rmdir "$work"
```

The test checks image dimensions, a translucent pixel, the width and height
of the text `AB` and a missing-file error. Then follow
[Reopen a saved layout](../example/README.md#reopen-a-saved-layout) from
two different working directories to check the settings location.
