export module fungl.audio:recording_device;

import std;

export extern "C++" namespace fungl::audio
{
    // Keep the enumeration session alive so device identities survive until open.
    class RecordingDevice
    {
    public:
        [[nodiscard]] auto name() const noexcept -> const std::string&
        {
            return name_;
        }

    private:
        friend class Microphone;
        struct Session;

        RecordingDevice(std::shared_ptr<Session> session, std::uint32_t id, std::string name);

        std::shared_ptr<Session> session_;
        std::uint32_t id_;
        std::string name_;
    };
}
