export module fungl.ui:control_info;

import std;
import :control_flags;
import :layout;

import fungl;
import fungl.scene;
import :control;
import :control_id;
import :size_policy;
import :style;
import :palette;
import :paint_kind;

export extern "C++" namespace fungl::ui
{
    struct ControlInfo
    {
        Control value;
        std::optional<ControlId> parent;
        std::optional<scene::NodeId> sceneParent;
        std::string name;
        EnumFlags<ControlFlags> flags;
        EnumFlags<ControlFlags> effectiveFlags;
        std::optional<Layout> layout;
        std::optional<Layout> itemLayout;
        SizePolicy sizePolicy;
        std::optional<Bounds> manualBounds;
        Style style;
        Palette palette;
        std::map<PaintKind, Style> stylesByKind;
        std::map<PaintKind, Palette> palettesByKind;
        std::vector<Palette> itemPalettes;
        bool customPainter{};
    };
}

// Resolve the implicit special members here so GCC 16 can import their
// exception specifications when destroying an expected<ControlInfo, Error>.
static_assert(std::default_initializable<fungl::ui::ControlInfo> && std::copyable<fungl::ui::ControlInfo>);
