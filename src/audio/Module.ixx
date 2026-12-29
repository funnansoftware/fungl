export module fungl.audio;

// The public partitions use extern "C++" so MSVC keeps the dotted module name
// out of symbols that CMake collects for WINDOWS_EXPORT_ALL_SYMBOLS.
export import :audio_device;
export import :capture_result;
export import :microphone;
export import :mixer;
export import :music_options;
export import :playback;
export import :recording_device;
export import :sound;
