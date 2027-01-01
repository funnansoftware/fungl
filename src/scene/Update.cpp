module fungl.scene;

import std;
import fungl;

extern "C++" namespace fungl::scene
{
    Update::Update(Scene & scene, detail::UpdateScope & scope) : scene_{scene}, scope_{scope}
    {
    }

    auto Update::addGroup(NodeId parent, std::source_location where) -> NodeId
    {
        return scope_.apply(where, [&] { return scene_.addGroup(parent); });
    }

    auto Update::setTransform(NodeId id, Transform2D local, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setTransform(id, local); });
    }

    auto Update::setTransforms(std::span<const TransformEdit> edits, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setTransforms(edits); });
    }

    auto Update::setViewport(NodeId group, std::optional<Viewport> viewport, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setViewport(group, viewport); });
    }

    auto Update::setCamera(NodeId group, std::optional<Camera> camera, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setCamera(group, camera); });
    }

    auto Update::setShader(NodeId id, std::optional<ShaderBinding> shader, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setShader(id, std::move(shader)); });
    }

    auto Update::setBlend(NodeId id, std::optional<BlendMode> blend, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setBlend(id, blend); });
    }

    auto Update::setRenderOrder(NodeId group, RenderOrder order, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setRenderOrder(group, order); });
    }

    auto Update::setVisible(NodeId id, bool visible, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.setVisible(id, visible); });
    }

    auto Update::moveBefore(NodeId id, std::optional<NodeId> before, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.moveBefore(id, before); });
    }

    auto Update::reparent(NodeId id, NodeId parent, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.reparent(id, parent); });
    }

    auto Update::remove(NodeId id, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return scene_.remove(id); });
    }
}
