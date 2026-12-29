add_library(fungl_audio)
add_library(fungl::audio ALIAS fungl_audio)
set_target_properties(fungl_audio PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(fungl_audio
    PRIVATE
        AudioDevice.cpp
        Microphone.cpp
        Mixer.cpp
        Sound.cpp
    PUBLIC FILE_SET cxx_modules TYPE CXX_MODULES FILES
        AudioDevice.ixx
        CaptureResult.ixx
        Microphone.ixx
        Mixer.ixx
        Module.ixx
        Playback.ixx
        RecordingDevice.ixx
        Sound.ixx
)
target_link_libraries(fungl_audio PUBLIC fungl PRIVATE SDL3::SDL3)
