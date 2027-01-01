export module fungl.ui:sync_report;

import std;
import :control_id;

import :paint_failure;

export extern "C++" namespace fungl::ui
{
    struct SyncReport
    {
        std::vector<PaintFailure> failures;
        std::vector<ControlId> unplaced;
    };
}
