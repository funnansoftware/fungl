#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#include <emscripten/em_macros.h>
#endif

#include "PngDialog.h"

#include "Artwork.h"
#include "Painter.h"

#ifdef __EMSCRIPTEN__
extern "C" EMSCRIPTEN_KEEPALIVE auto WakePngDialog() noexcept -> void
{
    try
    {
        std::ignore = fungl::Window::wakeEventLoop();
    }
    catch (...)
    {
        // A short timed wait also runs while the dialog is open.
        return;
    }
}

// Keep selections in the page until the main loop takes them. Never retain a
// view of Wasm memory or call back through a pointer to a destroyed painter.
// clang-format off
EM_JS(int, CanSavePng, (), {
    return typeof window.showSaveFilePicker === 'function';
});

EM_JS(void, ChoosePng, (const void* owner, const void* bytes, int count), {
    const dialogs = Module['pngDialogs'] ||= new Map();
    const request = {state: 0};
    dialogs.set(owner, request);
    const live = () => dialogs.get(owner) === request;
    const finish = (state, data) => {
        if (!live() || request.state) return;
        request.state = state;
        request.bytes = data;
        Module['_WakePngDialog']();
    };
    const open = async () => {
        const input = document.createElement('input');
        input.type = 'file';
        input.accept = 'image/png,.png';
        request.input = input;
        input.oncancel = () => finish(-1);
        input.onchange = async () => {
            const file = input.files[0];
            if (!file) return finish(-1);
            try {
                const data = new Uint8Array(await file.arrayBuffer());
                if (!data.length || data.length > 0x7fffffff) return finish(-2);
                finish(data.length, data);
            } catch {
                finish(-2);
            }
        };
        if (input.showPicker) input.showPicker();
        else input.click();
    };
    const save = async () => {
        const data = HEAPU8.slice(bytes, bytes + count);
        let file;
        try {
            file = await window.showSaveFilePicker({
                suggestedName: 'pixel-painter.png',
                types: [{description: 'PNG image', accept: {'image/png': ['.png']}}]
            });
        } catch (error) {
            return finish(error.name === 'AbortError' ? -1 : -2);
        }
        if (!live()) return;
        const stream = await file.createWritable();
        try {
            if (!live()) return await stream.abort();
            await stream.write(data);
            if (!live()) return await stream.abort();
            await stream.close();
            finish(-3);
        } catch {
            finish(-2);
            await stream.abort();
        }
    };
    (count ? save() : open()).catch(() => finish(-2));
});

EM_JS(int, PngSelection, (const void* owner), {
    return Module['pngDialogs'].get(owner).state;
});

EM_JS(void, CopyPng, (const void* owner, void* destination), {
    HEAPU8.set(Module['pngDialogs'].get(owner).bytes, destination);
});

EM_JS(void, ForgetPng, (const void* owner), {
    const dialogs = Module['pngDialogs'];
    const request = dialogs.get(owner);
    if (request.input) request.input.oncancel = request.input.onchange = null;
    dialogs.delete(owner);
});
// clang-format on
#endif

namespace
{
    // Check the PNG signature and IHDR dimensions before decoding an arbitrary file.
    constexpr std::array<unsigned char, 24> Header{0x89, 'P', 'N', 'G', 13, 10, 26, 10,         0, 0, 0, 13,
                                                   'I',  'H', 'D', 'R', 0,  0,  0,  CanvasSide, 0, 0, 0, CanvasSide};

    [[nodiscard]] auto InvalidArtwork() -> std::unexpected<fungl::Error>
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "Choose a 16 x 16 PNG."}};
    }

    [[nodiscard]] auto ReadPng(const std::filesystem::path& path) -> std::expected<fungl::Image, fungl::Error>
    {
        std::ifstream input{path, std::ios::binary};

        if (!input)
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::ImageLoadFailed, .message = "Could not read the selected PNG."}};
        }

        std::array<char, std::size(Header)> prefix{};
        input.read(std::data(prefix), std::ssize(prefix));

        if (!input || !std::ranges::equal(std::as_bytes(std::span{prefix}), std::as_bytes(std::span{Header})))
        {
            return InvalidArtwork();
        }

        return fungl::Image::create(path);
    }

#ifdef __EMSCRIPTEN__
    auto Start(Painter& painter, const void* owner) -> bool
    {
        if (painter.dialog == FileDialog::Mode::Open)
        {
            ChoosePng(owner, nullptr, 0);
            return true;
        }

        if (CanSavePng() == 0)
        {
            // Browsers without file system access can still download the image.
            painter.dialog.reset();
            painter.save();
            return false;
        }

        const auto png = painter.image.encodePng();

        if (!png)
        {
            painter.finishDialog(std::unexpected{png.error()});
            return false;
        }

        ChoosePng(owner, std::data(*png), static_cast<int>(std::size(*png)));
        return true;
    }

    auto Finish(Painter& painter, const void* owner, int selection) -> void
    {
        constexpr int canceled = -1;
        constexpr int failed = -2;
        constexpr int saved = -3;

        switch (selection)
        {
            case canceled:
                painter.finishDialog(false);
                return;
            case failed:
                painter.finishDialog(std::unexpected{
                    fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Could not complete the browser file request."}});
                return;
            case saved:
                painter.finishDialog(true);
                return;
            default:
                break;
        }

        std::vector<std::byte> bytes(static_cast<std::size_t>(selection));
        CopyPng(owner, std::data(bytes));

        if (!std::ranges::starts_with(bytes, std::as_bytes(std::span{Header})))
        {
            painter.opened(InvalidArtwork());
            return;
        }

        painter.opened(fungl::Image::create(std::span{bytes}));
    }
#endif
}

PngDialog::~PngDialog()
{
#ifdef __EMSCRIPTEN__
    if (pending_)
    {
        ForgetPng(this);
    }
#endif
}

auto PngDialog::update(Painter& painter) -> void
{
    if (!painter.dialog)
    {
        return;
    }

#ifdef __EMSCRIPTEN__
    if (!pending_)
    {
        pending_ = Start(painter, this);
        return;
    }

    if (const int selection = PngSelection(this); selection != 0)
    {
        Finish(painter, this, selection);
        ForgetPng(this);
        pending_ = false;
    }
#else
    if (!dialog_.pending())
    {
        const auto name = *painter.dialog == FileDialog::Mode::Save ? std::filesystem::path{"pixel-painter.png"} : std::filesystem::path{};
        dialog_.show(*painter.dialog, "PNG image", "png", name);
    }

    if (auto selection = dialog_.take())
    {
        complete(painter, *selection);
    }
#endif
}

auto PngDialog::complete(Painter& painter, const FileDialog::Result& selection) -> void
{
    if (!painter.dialog)
    {
        return;
    }

    if (!selection)
    {
        painter.finishDialog(std::unexpected{selection.error()});
    }
    else if (!*selection)
    {
        painter.finishDialog(false);
    }
    else if (*painter.dialog == FileDialog::Mode::Open)
    {
        painter.opened(ReadPng(**selection));
    }
    else
    {
        const auto result =
            painter.image.encodePng().and_then([&](std::span<const std::byte> bytes) { return FileDialog::save(**selection, bytes); });
        painter.finishDialog(result.transform([] { return true; }));
    }
}
