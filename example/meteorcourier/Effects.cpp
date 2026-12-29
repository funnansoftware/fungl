#include "Effects.h"

namespace
{
    using fungl::audio::Sound;

    // Sweep the pitch while the sound fades. A short attack avoids a click.
    [[nodiscard]] auto Sweep(float startHz, float endHz) -> std::expected<Sound, fungl::Error>
    {
        constexpr int samplesPerMs = Sound::SampleRate / 1000;
        constexpr int sampleCount = 380 * samplesPerMs;
        constexpr float attackSamples = 3 * samplesPerMs;
        constexpr float radiansPerHz = 2 * std::numbers::pi_v<float> / Sound::SampleRate;
        std::vector<float> samples(sampleCount);
        float phase{};

        for (auto&& [index, sample] : std::views::zip(std::views::iota(0UZ), samples))
        {
            const auto position = static_cast<float>(index);
            const float attack = std::min(1.0F, position / attackSamples);
            const float fade = 1.0F - (position / sampleCount);
            phase += std::lerp(endHz, startHz, fade * fade) * radiansPerHz;
            sample = attack * fade * std::sin(phase);
        }

        return Sound::fromSamples(samples, Sound::SampleRate);
    }
}

auto Effects::create() -> std::expected<Effects, fungl::Error>
{
    auto device = fungl::audio::AudioDevice::create();

    if (!device)
    {
        return std::unexpected{std::move(device.error())};
    }

    constexpr float crystalStartHz = 820;
    constexpr float crystalEndHz = 2150;
    auto pickup = Sweep(crystalStartHz, crystalEndHz);

    if (!pickup)
    {
        return std::unexpected{std::move(pickup.error())};
    }

    constexpr float meteorStartHz = 220;
    constexpr float meteorEndHz = 36;
    auto impact = Sweep(meteorStartHz, meteorEndHz);

    if (!impact)
    {
        return std::unexpected{std::move(impact.error())};
    }

    return Effects{.device = std::move(*device), .pickup = std::move(*pickup), .impact = std::move(*impact)};
}

auto Effects::play(FlightEvents events) -> void
{
    constexpr float pickupVolume = 0.18F;
    constexpr float impactVolume = 0.4F;

    const auto playSound = [this](const Sound& sound, float volume)
    {
        if (auto result = device.play(sound, volume); !result)
        {
            std::cerr << result.error().message << '\n';
        }
    };

    for (int i = 0; i < events.pickups; ++i)
    {
        playSound(pickup, pickupVolume);
    }

    if (events.hit)
    {
        playSound(impact, impactVolume);
    }
}
