export module fungl.audio:capture_result;

import std;

export extern "C++" namespace fungl::audio
{
    struct CaptureResult
    {
        std::size_t count{};   // Mono samples written to the caller's buffer.
        std::size_t dropped{}; // Older samples overwritten since the preceding read.
    };
}
