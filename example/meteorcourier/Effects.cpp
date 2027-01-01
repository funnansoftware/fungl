#include "Effects.h"

#include "Actions.h"

namespace
{
    using fungl::audio::Sound;

    auto CycleVolume(int& percent, auto setVolume) -> void
    {
        constexpr int step = 25;
        const int next = percent == 0 ? Effects::FullVolume : percent - step;

        if (auto changed = setVolume(static_cast<float>(next) / Effects::FullVolume))
        {
            percent = next;
        }
        else
        {
            std::cerr << changed.error().message << '\n';
        }
    }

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

    return Effects{.device = std::move(*device), .pickup = std::move(*pickup), .impact = std::move(*impact), .music = {}};
}

auto Effects::suspend() -> void
{
    device.stopEffects();

    if (music)
    {
        music->pause();
    }
}

auto Effects::transition(Flight::Phase before, Flight::Phase after, const std::filesystem::path& track) -> void
{
    using enum Flight::Phase;

    if (after == Paused)
    {
        suspend();
    }
    else if (after == Flying && before == Paused)
    {
        if (music)
        {
            music->resume();
        }
    }
    else if (after == Flying)
    {
        // Start each flight at the beginning of the track. Keep both volume settings.
        device.stopAll();

        if (!std::empty(track))
        {
            constexpr float trackGain = 0.25F;
            auto started = device.playMusic(track, {.loop = true, .volume = trackGain});
            musicFailed = !started;

            if (started)
            {
                music = *started;
            }
            else
            {
                std::cerr << started.error().message << '\n';
            }
        }
    }
    else if (music)
    {
        device.stopAll();
        music.reset();
    }
}

auto Effects::update(const Actions& actions) -> void
{
    if (actions.effectsVolume)
    {
        CycleVolume(effectsPercent, [this](float volume) { return device.setEffectsVolume(volume); });
    }

    if (!music)
    {
        return;
    }

    if (actions.musicVolume)
    {
        CycleVolume(musicPercent, [this](float volume) { return device.setMusicVolume(volume); });
    }

    if (auto updated = device.updateMusic(); !updated)
    {
        std::cerr << updated.error().message << '\n';
        music->stop();
        music.reset();
        musicFailed = true;
    }
}

auto Effects::status() const -> std::string
{
    const auto effects = std::format("F OR RB  FX {}%", effectsPercent);

    if (music)
    {
        return std::format("M OR LB  MUSIC {}%    {}", musicPercent, effects);
    }

    return musicFailed ? "WAV ERROR    " + effects : effects;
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
