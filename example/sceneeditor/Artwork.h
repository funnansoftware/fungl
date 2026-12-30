#pragma once

#include "SceneEditor.h"

[[nodiscard]] auto MakeCollage() -> std::expected<SceneEditor, fungl::Error>;
