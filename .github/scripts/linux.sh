#!/usr/bin/env bash
set -euo pipefail

./vcpkg/bootstrap-vcpkg.sh -disableMetrics

case "$PRESET" in
    linux-clang-debug)
        cmake --preset "$PRESET" -DFUNGL_CLANG_TIDY_BASE="$TIDY_BASE"
        cmake --build --preset "$PRESET" --target clang-format-check
        cmake --build --preset "$PRESET" --target clang-tidy-diff --parallel 4
        ;;
    linux-clang-coverage)
        cmake --preset "$PRESET"
        SDL_VIDEO_DRIVER=x11 SDL_GPU_DRIVER=vulkan xvfb-run -a \
            cmake --build --preset "$PRESET" --target llvm-coverage --parallel 4
        ;;
    *)
        cmake --preset "$PRESET"
        cmake --build --preset "$PRESET" --parallel 4
        ctest --preset "$PRESET-unit"
        SDL_VIDEO_DRIVER=x11 SDL_GPU_DRIVER=vulkan xvfb-run -a ctest --preset "$PRESET-gpu"
        ;;
esac
