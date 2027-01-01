#pragma once

#include "Input.h"

#ifndef __EMSCRIPTEN__
#include "../common/FileDialog.h"
#endif

// Keep chooser, clipboard and close policy in the example, outside the document.
class EditorSession
{
public:
    using Confirm = std::function<bool()>;
    explicit EditorSession(std::filesystem::path path, Confirm discard = {});
    [[nodiscard]] auto name() const -> std::string;
    [[nodiscard]] auto pending() const -> bool;
#ifndef __EMSCRIPTEN__
    // A host-supplied chooser can complete through the same queue as the SDL dialog.
    [[nodiscard]] auto beginDialog(FileDialog::Mode mode) -> FileDialog::Completion;
#endif
    [[nodiscard]] auto update(fungl::Window& window, Document& document, View& view, std::span<const Input::Action> actions, std::string_view paste)
        -> std::string_view;

private:
    auto command(Input::Command action, fungl::Window& window, Document& document, View& view) -> void;
    auto open(Document& document, View& view, Document replacement, std::filesystem::path path) -> void;
    auto poll(Document& document, View& view) -> void;
    auto save(Document& document, View& view, const std::filesystem::path& path) -> void;

    Confirm discard_;
    std::filesystem::path path_;
#ifdef __EMSCRIPTEN__
    bool choosing_{};
#else
    FileDialog dialog_;
    FileDialog::Mode mode_{};
#endif
};
