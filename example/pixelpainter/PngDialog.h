#pragma once

#include "../common/FileDialog.h"

struct Painter;

class PngDialog
{
public:
    PngDialog() = default;
    ~PngDialog();
    PngDialog(const PngDialog&) = delete;
    PngDialog(PngDialog&&) = delete;
    auto operator=(const PngDialog&) -> PngDialog& = delete;
    auto operator=(PngDialog&&) -> PngDialog& = delete;

    // Run on the owning window's thread, outside event dispatch.
    auto update(Painter& painter) -> void;
    static auto complete(Painter& painter, const FileDialog::Result& selection) -> void;

private:
#ifdef __EMSCRIPTEN__
    bool pending_{};
#else
    FileDialog dialog_;
#endif
};
