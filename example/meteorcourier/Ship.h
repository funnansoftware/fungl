#pragma once

import std;
import fungl;
import fungl.assets;
import fungl.scene;

struct Flight;

class Ship
{
public:
    [[nodiscard]] static auto create(const fungl::Texture& sheet) -> std::expected<Ship, fungl::Error>;
    [[nodiscard]] auto replaceHull(fungl::assets::Cache& cache, const std::filesystem::path& path, std::span<const std::byte> bytes)
        -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto update(const Flight& state, std::chrono::nanoseconds time) -> std::expected<void, fungl::Error>;

    [[nodiscard]] auto scene() const noexcept -> const fungl::scene::Scene&;
    [[nodiscard]] auto custom() const noexcept -> bool;

private:
    Ship(const fungl::Texture& sheet, fungl::SpriteAnimation animation);

    fungl::scene::Scene scene_;
    fungl::scene::NodeId flame_;
    fungl::scene::NodeId hull_;
    fungl::Sprite exhaust_;
    fungl::SpriteAnimation animation_;
    std::chrono::nanoseconds previousTime_{};
    bool custom_{};
};
