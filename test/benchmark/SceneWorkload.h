#pragma once

import std;
import fungl;
import fungl.scene;

class SceneWorkload
{
public:
    static constexpr int Pane = 512;
    static constexpr fungl::Size Extent{.width = 2 * Pane, .height = Pane};

    // Number of 512 x 512 panels in the scene.
    enum class Grid : std::uint8_t
    {
        Single = 1,
        Control = 2,
        Large = 16
    };

    enum class Motion : std::uint8_t
    {
        Still,
        Pan,
        Center,
        Corner,
        Groups,
        Nested,
        Batched,
        Hidden,
        Return
    };

    struct Sweep
    {
        std::size_t tiles;
        std::size_t levels;
        bool batched;
    };

    [[nodiscard]] static auto create(Grid grid = Grid::Single) -> std::expected<SceneWorkload, fungl::Error>;
    [[nodiscard]] auto edit(Motion motion, std::size_t frame) -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto edit(Sweep sweep, std::size_t frame) -> std::expected<void, fungl::Error>;
    auto draw(fungl::RenderTarget& target, std::size_t views) const -> void;

private:
    SceneWorkload() = default;

    static constexpr std::size_t Tiles = 16;
    static constexpr std::size_t Depth = 4;
    static constexpr std::size_t CenterTile = ((Tiles / 2) * Tiles) + (Tiles / 2);
    using Chain = std::array<fungl::scene::NodeId, Depth>;

    [[nodiscard]] auto addTile(std::size_t tile, fungl::Point origin, bool overlap) -> std::expected<Chain, fungl::Error>;
    [[nodiscard]] auto returnToTile(std::size_t frame) -> std::expected<void, fungl::Error>;

    fungl::scene::Scene scene_;
    std::array<Chain, Tiles * Tiles> groups_;
    fungl::scene::NodeId hidden_;
    std::vector<fungl::scene::TransformEdit> edits_;
    float pan_{};
};
