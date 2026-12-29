find_path(DRLIBS_INCLUDE_DIR dr_wav.h REQUIRED)

add_library(fungl_audio)
add_library(fungl::audio ALIAS fungl_audio)
set_target_properties(fungl_audio PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(fungl_audio
    PRIVATE
        AudioDevice.cpp
        Microphone.cpp
        Mixer.cpp
        Sound.cpp
    PRIVATE FILE_SET private_modules TYPE CXX_MODULES FILES
        MusicStream.cpp
    PUBLIC FILE_SET cxx_modules TYPE CXX_MODULES FILES
        AudioDevice.ixx
        CaptureResult.ixx
        Microphone.ixx
        Mixer.ixx
        Module.ixx
        MusicOptions.ixx
        Playback.ixx
        RecordingDevice.ixx
        Sound.ixx
)
target_include_directories(fungl_audio SYSTEM PRIVATE "${DRLIBS_INCLUDE_DIR}")
target_link_libraries(fungl_audio PUBLIC fungl PRIVATE SDL3::SDL3)
