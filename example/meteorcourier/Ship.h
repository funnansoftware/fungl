#pragma once

import std;
import fungl;
import fungl.scene;

struct Flight;

class Ship
{
public:
    [[nodiscard]] static auto create(const std::filesystem::path& path, const fungl::Texture& sheet) -> std::expected<Ship, fungl::Error>;
    [[nodiscard]] auto update(const Flight& state, std::chrono::nanoseconds time) -> std::expected<void, fungl::Error>;

    [[nodiscard]] auto scene() const noexcept -> const fungl::scene::Scene&;
    [[nodiscard]] auto custom() const noexcept -> bool;

private:
    Ship(const fungl::Texture& sheet, fungl::SpriteAnimation animation, bool useCustom);

    fungl::scene::Scene scene_;
    fungl::scene::NodeId flame_;
    fungl::Sprite exhaust_;
    fungl::SpriteAnimation animation_;
    std::chrono::nanoseconds previousTime_{};
    bool custom_;
};
