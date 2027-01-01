#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#else
#include <SDL3/SDL_messagebox.h>
#endif

#include "EditorSession.h"

#include "EditorFile.h"
#include "View.h"

#ifdef __EMSCRIPTEN__
// Only the main loop can replace a document. Async events own their
// bytes in the page and never retain a pointer into the editor.
// clang-format off
EM_JS(void, OpenDocument, (), {
    const picker = document.getElementById('open');
    const request = Module['editorRequest'] = {};
    const finish = result => {
        if (request !== Module['editorRequest'] || request.result) return;
        picker.oncancel = picker.onchange = null;
        picker.value = "";
        request.result = result;
        Module['_WakeForPaste']();
    };
    picker.value = "";
    picker.oncancel = () => finish(-1);
    picker.onchange = async () => {
        const file = picker.files[0];
        if (!file) return finish(-1);
        if (file.size > 0x7ffffffe) return finish(-2);
        try {
            request.bytes = new Uint8Array(await file.arrayBuffer());
            request.name = file.name;
            finish(request.bytes.length + 1);
        } catch {
            finish(-2);
        }
    };
    try {
        if (picker.showPicker) picker.showPicker();
        else picker.click();
    } catch {
        finish(-2);
    }
});

EM_JS(int, OpenResult, (), {
    const result = Module['editorRequest'].result || 0;
    if (result < 0) delete Module['editorRequest'];
    return result;
});

EM_JS(char*, TakeDocument, (void* destination), {
    const request = Module['editorRequest'];
    delete Module['editorRequest'];
    HEAPU8.set(request.bytes, destination);
    return stringToNewUTF8(request.name);
});

EM_JS(int, DownloadDocument, (const char* name, const void* bytes, int length), {
    try {
        const blob = new Blob([HEAPU8.slice(bytes, bytes + length)], {type: 'text/plain;charset=utf-8'});
        const link = document.createElement('a');
        link.download = UTF8ToString(name);
        link.href = URL.createObjectURL(blob);
        setTimeout(() => URL.revokeObjectURL(link.href), 60000);
        link.click();
        return 1;
    } catch {
        return 0;
    }
});

EM_JS(int, ConfirmDiscard, (), {
    return window.confirm('Discard unsaved changes?') ? 1 : 0;
});

EM_JS(void, EditorState, (int dirty, const char* selection), {
    Module['dirty'] = dirty;
    Module['selection'] = UTF8ToString(selection);
});
// clang-format on
#else
namespace
{
    [[nodiscard]] auto ConfirmDiscard() -> bool
    {
        constexpr std::array<SDL_MessageBoxButtonData, 2> buttons{{
            {.flags = SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, .buttonID = 0, .text = "Keep Editing"},
            {.flags = 0, .buttonID = 1, .text = "Discard"},
        }};
        const SDL_MessageBoxData prompt{.flags = SDL_MESSAGEBOX_WARNING,
                                        .window = nullptr,
                                        .title = "Text Editor",
                                        .message = "Discard unsaved changes?",
                                        .numbuttons = static_cast<int>(std::size(buttons)),
                                        .buttons = std::data(buttons),
                                        .colorScheme = nullptr};
        int selected{};
        return SDL_ShowMessageBox(&prompt, &selected) && selected == 1;
    }

    auto Clipboard(Input::Command action, const fungl::Window& window, Document& document, View& view) -> void
    {
        if (action == Input::Command::Paste)
        {
            const auto text = window.getClipboardText();

            if (!text)
            {
                view.notice("Paste failed");
                return;
            }

            document.insert(*text);
        }
        else if (document.selected())
        {
            if (auto copied = window.setClipboardText(document.selectedText()); !copied)
            {
                view.notice("Copy failed");
                return;
            }

            if (action == Input::Command::Cut)
            {
                document.erase();
            }
        }

        view.reveal(document);
    }
}
#endif

EditorSession::EditorSession(std::filesystem::path path, Confirm discard)
    : discard_{discard ? std::move(discard) : ConfirmDiscard}, path_{std::move(path)}
{
}

auto EditorSession::name() const -> std::string
{
    if (std::empty(path_))
    {
        return "observations.txt";
    }

    const auto bytes = path_.filename().u8string();
    return {std::begin(bytes), std::end(bytes)};
}

auto EditorSession::pending() const -> bool
{
#ifdef __EMSCRIPTEN__
    return choosing_;
#else
    return dialog_.pending();
#endif
}

#ifndef __EMSCRIPTEN__
auto EditorSession::beginDialog(FileDialog::Mode mode) -> FileDialog::Completion
{
    auto done = dialog_.begin();

    if (done)
    {
        mode_ = mode;
    }

    return done;
}
#endif

auto EditorSession::open(Document& document, View& view, Document replacement, std::filesystem::path path) -> void
{
    // Ask after loading succeeds, including edits made while the chooser was open.
    if (document.dirty() && !discard_())
    {
        return;
    }

    view.compose(document, {});
    document = std::move(replacement);
    path_ = std::move(path);
    view.setName(name());
    view.reveal(document);
    view.notice("Opened");
}

auto EditorSession::save(Document& document, View& view, [[maybe_unused]] const std::filesystem::path& path) -> void
{
#ifdef __EMSCRIPTEN__
    const auto text = document.text();

    if (!std::in_range<int>(std::size(text)) || !DownloadDocument(name().c_str(), std::data(text), static_cast<int>(std::size(text))))
    {
        view.notice("Download failed");
        return;
    }

    // The browser can cancel a download after handing it off. Keep the dirty flag.
    view.notice("Download requested. Check the file before closing.");
#else
    if (auto saved = EditorFile::save(path, document); !saved)
    {
        view.notice(saved.error().message);
        return;
    }

    path_ = path;
    view.setName(name());
    view.notice("Saved");
#endif
}

auto EditorSession::command(Input::Command action, fungl::Window& window, Document& document, View& view) -> void
{
    using enum Input::Command;

    if (action == Close)
    {
        if (!document.dirty() || discard_())
        {
            window.close();
        }

        return;
    }

    if (pending())
    {
        return;
    }

#ifdef __EMSCRIPTEN__
    if (action == Open)
    {
        choosing_ = true;
        OpenDocument();
    }
    else if (action == Save || action == SaveAs)
    {
        save(document, view, path_);
    }
#else
    if (action == Save && !std::empty(path_))
    {
        save(document, view, path_);
    }
    else if (action == Save || action == SaveAs || action == Open)
    {
        mode_ = action == Open ? FileDialog::Mode::Open : FileDialog::Mode::Save;
        dialog_.show(mode_, "Text files", "txt", path_);
    }
    else
    {
        Clipboard(action, window, document, view);
    }
#endif
}

auto EditorSession::poll(Document& document, View& view) -> void
{
#ifdef __EMSCRIPTEN__
    if (!choosing_)
    {
        return;
    }

    const int result = OpenResult();

    if (result == 0)
    {
        return;
    }

    choosing_ = false;

    if (result < 0)
    {
        view.notice(result == -1 ? "Open canceled" : "Could not open the file");
        return;
    }

    std::string bytes(static_cast<std::size_t>(result - 1), '\0');
    const std::unique_ptr<char, decltype(&std::free)> filename{TakeDocument(std::data(bytes)), std::free};

    if (filename)
    {
        open(document, view, Document{bytes}, filename.get());
    }
    else
    {
        view.notice("Could not read the filename");
    }
#else
    const auto result = dialog_.take();

    if (!result)
    {
        return;
    }

    if (!*result || !**result)
    {
        view.notice(*result ? "Canceled" : "File dialog failed");
        return;
    }

    const auto& path = ***result;

    if (mode_ == FileDialog::Mode::Save)
    {
        save(document, view, path);
        return;
    }

    auto loaded = EditorFile::open(path);

    if (!loaded)
    {
        view.notice(loaded.error().message);
        return;
    }

    open(document, view, *std::move(loaded), path);
#endif
}

auto EditorSession::update(fungl::Window& window, Document& document, View& view, std::span<const Input::Action> actions, std::string_view paste)
    -> std::string_view
{
    const auto handle = [&](Input::Command action)
    {
        if (window.isOpen())
        {
            command(action, window, document, view);
        }
    };
    const auto operation = Input::apply(document, view, actions, paste, handle);

    if (window.isOpen())
    {
#ifdef __EMSCRIPTEN__
        const bool refresh = !std::empty(actions) || choosing_;
#endif
        poll(document, view);
#ifdef __EMSCRIPTEN__
        // Copy a large selection only after input, never on an idle blink.
        if (refresh)
        {
            EditorState(document.dirty(), document.selectedText().c_str());
        }
#endif
    }

    return operation;
}
