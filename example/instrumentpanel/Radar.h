#pragma once

#include "InstrumentPanel.h"
#include "PanelLayout.h"

namespace panel
{
    class Radar
    {
    public:
        explicit Radar(const fungl::Font* font = nullptr);
        auto draw(fungl::RenderTarget& target, const PanelLayout& layout, const InstrumentPanel& instruments, float density) -> void;

    private:
        std::vector<fungl::Text> labels_;
    };
}
