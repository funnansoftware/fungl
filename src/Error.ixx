export module fungl:error;

import std;

export namespace fungl
{
    enum class ErrorCode
    {
        InitializationFailed,
        DeviceCreationFailed,
        WindowCreationFailed,
        WindowOperationFailed,
        ShaderCreationFailed,
        PipelineCreationFailed,
        PresentationFailed,
        EventHandlerFailed,
        FontLoadFailed,
        TextRenderingFailed
    };

    struct Error
    {
        ErrorCode code;
        std::string message;
    };
}
