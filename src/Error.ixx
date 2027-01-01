export module fungl:error;

import std;

export namespace fungl
{
    enum class ErrorCode : std::uint8_t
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
        TextRenderingFailed,
        InvalidImage,
        ImageLoadFailed,
        ImageSaveFailed,
        TextureCreationFailed,
        TextureUpdateFailed,
        GamepadOpenFailed,
        InvalidRenderId,
        InvalidTransform,
        InvalidNodeId,
        InvalidOperation,
        InvalidClip,
        InvalidBlendMode,
        InvalidShaderParameters,
        IncompatibleShader,
        SoundLoadFailed,
        AudioPlaybackFailed,
        AudioCaptureFailed,
        GamepadNotConnected,
        GamepadQueryFailed,
        GamepadRumbleUnsupported,
        GamepadRumbleFailed,
        InvalidAnimation,
        TextureCaptureFailed,
        AssetLoadFailed,
        WindowCaptureFailed,
        MultisamplingUnsupported,
        InvalidStroke,
        InvalidFill,
        InvalidControlId
    };

    struct Error
    {
        ErrorCode code;
        std::string message;
    };
}
