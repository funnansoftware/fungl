#pragma once

#ifndef FUNGL_SCENE_BATCH_TESTS
import std;
import fungl;
import fungl.scene;
#endif

namespace test
{
    extern "C++" struct TransformEdit
    {
        fungl::scene::NodeId id;
        fungl::Transform2D local;
    };

    // Apply one final pose. Every input must be valid, and the last edit to each node wins.
    extern "C++" [[nodiscard]] auto SetTransforms(fungl::scene::Scene& scene, std::span<const TransformEdit> edits)
        -> std::expected<void, fungl::Error>;
}
