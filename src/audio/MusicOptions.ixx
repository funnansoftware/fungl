export module fungl.audio:music_options;

export extern "C++" namespace fungl::audio
{
    struct MusicOptions
    {
        bool loop{};
        float volume{1.0F};
    };
}
