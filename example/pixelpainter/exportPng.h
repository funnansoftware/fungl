#pragma once

import std;
import fungl;

[[nodiscard]] auto ExportPng(const fungl::Image& image) -> std::expected<void, fungl::Error>;
