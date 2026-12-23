#ifndef FUNGL_TEST_SUPPORT_WINDOW_TEST_ACCESS_H
#define FUNGL_TEST_SUPPORT_WINDOW_TEST_ACCESS_H

// Both callers have imported std and fungl. Give the test bridge global
// module linkage even when it is defined in a fungl implementation unit.
namespace test
{
    extern "C++" [[nodiscard]] auto ObservePending(fungl::Window& window) noexcept -> std::weak_ptr<const fungl::DrawList>;
    extern "C++" [[nodiscard]] auto CaptureFrame(const fungl::Window& window) -> std::expected<fungl::Image, fungl::Error>;
}

#endif
