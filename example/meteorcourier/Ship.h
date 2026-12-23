#ifndef FUNGL_EXAMPLE_METEORCOURIER_SHIP_H
#define FUNGL_EXAMPLE_METEORCOURIER_SHIP_H

import std;
import fungl;
import fungl.scene;

struct Flight;

class Ship
{
public:
    [[nodiscard]] static auto create(const std::filesystem::path& path, const fungl::Texture& sheet) -> std::expected<Ship, fungl::Error>;
    [[nodiscard]] auto update(const Flight& state, float time) -> std::expected<void, fungl::Error>;

    [[nodiscard]] auto scene() const noexcept -> const fungl::scene::Scene&;
    [[nodiscard]] auto custom() const noexcept -> bool;

private:
    Ship(const fungl::Texture& sheet, bool useCustom);

    fungl::scene::Scene scene_;
    fungl::scene::NodeId flame_;
    fungl::Sprite exhaust_;
    bool custom_;
};

#endif
