#!/usr/bin/env bash
set -euo pipefail

./vcpkg/bootstrap-vcpkg.sh -disableMetrics

case "$PRESET" in
    linux-clang-debug)
        # Pushes and manual runs have no PR base. Configuration changes can
        # affect diagnostics even in files that the PR didn't edit.
        tidy_target=clang-tidy
        if [[ -n "${TIDY_BASE:-}" ]]; then
            config_changes=$(git diff --name-only --no-renames "$TIDY_BASE" HEAD -- \
                ':(glob)**/.clang-tidy' ':(glob)**/.clang-format' \
                ':(glob)**/CMakeLists.txt' ':(glob)**/*.cmake' CMakePresets.json cmake \
                .gitmodules vcpkg vcpkg.json vcpkg-configuration.json \
                .devcontainer .github/actions/setup-build \
                .github/scripts/linux.sh .github/workflows/linux.yml)

            if [[ -z "$config_changes" ]]; then
                tidy_target=clang-tidy-changed
            fi
        fi

        cmake --preset "$PRESET" -DFUNGL_CLANG_TIDY_BASE="${TIDY_BASE:-origin/main}"
        cmake --build --preset "$PRESET" --target clang-format-check
        echo "Running $tidy_target"
        cmake --build --preset "$PRESET" --target "$tidy_target" --parallel 4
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
