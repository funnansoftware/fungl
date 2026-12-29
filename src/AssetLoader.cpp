module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :file;
import :sdl_error;

namespace fungl
{
    struct AssetLoader::State
    {
        enum class Phase : std::uint8_t
        {
            Idle,
            Queued,
            Reading,
            Ready,
            Stopping
        };

        std::mutex mutex;
        Phase phase{Phase::Idle};
        std::expected<std::optional<std::vector<std::byte>>, Error> result;

#ifndef __EMSCRIPTEN__
        SDL_Thread* worker{};
        std::condition_variable work;
        std::filesystem::path next;

        State() = default;
        State(const State&) = delete;
        State(State&&) = delete;
        auto operator=(const State&) -> State& = delete;
        auto operator=(State&&) -> State& = delete;

        ~State()
        {
            if (worker != nullptr)
            {
                {
                    const std::scoped_lock lock{mutex};
                    phase = Phase::Stopping;
                }

                work.notify_one();
                SDL_WaitThread(worker, nullptr);
            }
        }

        static auto SDLCALL run(void* data) -> int
        {
            auto& state = *static_cast<State*>(data);

            for (;;)
            {
                std::unique_lock lock{state.mutex};
                state.work.wait(lock, [&] { return state.phase == Phase::Queued || state.phase == Phase::Stopping; });

                if (state.phase == Phase::Stopping)
                {
                    return 0;
                }

                const auto path = std::move(state.next);
                state.phase = Phase::Reading;
                lock.unlock();
                state.complete(path);
            }
        }
#endif

        [[nodiscard]] auto read(const std::filesystem::path& path) -> std::expected<std::vector<std::byte>, Error>
        {
            constexpr auto code = ErrorCode::AssetLoadFailed;
            auto file = detail::OpenFile(path, code);

            if (!file)
            {
                return std::unexpected{std::move(file.error())};
            }

            std::vector<std::byte> bytes;
            constexpr auto chunkSize = 16UZ * 1024;
            std::array<std::byte, chunkSize> chunk{};

            for (;;)
            {
                const auto count = SDL_ReadIO(file->get(), std::data(chunk), std::size(chunk));
                const auto status = SDL_GetIOStatus(file->get());

                if (status != SDL_IO_STATUS_EOF && (status != SDL_IO_STATUS_READY || count == 0))
                {
                    return detail::SDLError(code, "SDL_ReadIO");
                }

                bytes.append_range(std::span{chunk}.first(count));

                if (status == SDL_IO_STATUS_EOF)
                {
                    return bytes;
                }

                const std::scoped_lock lock{mutex};

                if (phase != Phase::Reading)
                {
                    return {};
                }
            }
        }

        auto complete(const std::filesystem::path& path) -> void
        {
            std::expected<std::optional<std::vector<std::byte>>, Error> loaded;

            try
            {
                loaded = read(path);
            }
            catch (...)
            {
                // Defer allocating an error message to the owner thread.
                loaded = std::nullopt;
            }

            {
                const std::scoped_lock lock{mutex};

                // Only this worker can start another read. A retry queued during I/O wins.
                if (phase != Phase::Reading)
                {
                    return;
                }

                result = std::move(loaded);
                phase = Phase::Ready;
            }

            // A failed wake must not overwrite the result. A timed wait can still collect it.
            try
            {
                std::ignore = RenderWindow::wakeEventLoop();
            }
            catch (...)
            {
                // The owner can still poll if allocating the wake diagnostic failed.
                return;
            }
        }
    };

    AssetLoader::AssetLoader(std::unique_ptr<State> state) noexcept : state_{std::move(state)}
    {
    }

    AssetLoader::~AssetLoader() = default;
    AssetLoader::AssetLoader(AssetLoader&&) noexcept = default;
    auto AssetLoader::operator=(AssetLoader&&) noexcept -> AssetLoader& = default;

    auto AssetLoader::create() -> std::expected<AssetLoader, Error>
    {
        auto state = std::make_unique<State>();
#ifndef __EMSCRIPTEN__
        state->worker = SDL_CreateThread(State::run, "fungl asset loader", state.get());

        if (state->worker == nullptr)
        {
            return detail::SDLError(ErrorCode::InitializationFailed, "SDL_CreateThread");
        }
#endif
        return AssetLoader{std::move(state)};
    }

    auto AssetLoader::load(const std::filesystem::path& path) -> std::expected<void, Error>
    {
        if (!state_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot use a moved-from asset loader"}};
        }

        std::unique_lock lock{state_->mutex};

        if (state_->phase != State::Phase::Idle)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Poll or cancel the pending asset first"}};
        }

#ifdef __EMSCRIPTEN__
        state_->phase = State::Phase::Reading;
        lock.unlock();
        state_->complete(path);
#else
        state_->next = path;
        state_->phase = State::Phase::Queued;
        lock.unlock();
        state_->work.notify_one();
#endif
        return {};
    }

    auto AssetLoader::pending() const -> bool
    {
        if (!state_)
        {
            return false;
        }

        const std::scoped_lock lock{state_->mutex};
        return state_->phase != State::Phase::Idle;
    }

    auto AssetLoader::poll() -> std::expected<std::optional<std::vector<std::byte>>, Error>
    {
        if (!state_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot use a moved-from asset loader"}};
        }

        const std::scoped_lock lock{state_->mutex};

        if (state_->phase != State::Phase::Ready)
        {
            return std::nullopt;
        }

        state_->phase = State::Phase::Idle;

        if (state_->result && !*state_->result)
        {
            return std::unexpected{Error{.code = ErrorCode::AssetLoadFailed, .message = "Could not read asset into memory"}};
        }

        return std::move(state_->result);
    }

    auto AssetLoader::cancel() -> void
    {
        if (state_)
        {
            const std::scoped_lock lock{state_->mutex};
            state_->phase = State::Phase::Idle;
            state_->result = std::nullopt;
        }
    }
}
