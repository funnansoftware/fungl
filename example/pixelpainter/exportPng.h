#ifndef FUNGL_EXAMPLE_PIXELPAINTER_EXPORT_PNG_H
#define FUNGL_EXAMPLE_PIXELPAINTER_EXPORT_PNG_H

import std;
import fungl;

[[nodiscard]] auto ExportPng(const fungl::Image& image) -> std::expected<void, fungl::Error>;

#endif
