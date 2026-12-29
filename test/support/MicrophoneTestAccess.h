#pragma once

namespace test
{
    extern "C++" [[nodiscard]] auto MicrophoneStream(const fungl::audio::Microphone& input) noexcept -> SDL_AudioStream*;
}
