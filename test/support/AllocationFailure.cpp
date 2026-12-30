#include "AllocationFailure.h"

namespace
{
    struct Probe;

    // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
    thread_local const Probe* Current{};

    struct Probe
    {
        Probe(std::size_t ordinal, const std::function<void()>& callback) noexcept
            : failAt{ordinal}, handler{callback}, previous{std::exchange(Current, this)}
        {
        }

        ~Probe()
        {
            Current = previous;
        }

        Probe(const Probe&) = delete;
        Probe(Probe&&) = delete;
        auto operator=(const Probe&) -> Probe& = delete;
        auto operator=(Probe&&) -> Probe& = delete;

        std::size_t failAt;
        std::reference_wrapper<const std::function<void()>> handler;
        const Probe* previous;
        mutable std::size_t attempts{};
    };
}

namespace test
{
    auto CountAllocations(const std::function<void()>& operation) -> std::size_t
    {
        const std::function<void()> handler;
        const Probe probe{0, handler};
        operation();
        return probe.attempts;
    }

    auto NewContainersAllocate() -> bool
    {
        return CountAllocations([] { std::ignore = std::vector<int>{}; }) != 0;
    }

    auto ThrowsBadAlloc(const std::function<void()>& operation, std::size_t failAt, const std::function<void()>& handler) -> bool
    {
        const Probe probe{failAt, handler};

        try
        {
            operation();
            return false;
        }
        catch (const std::bad_alloc&)
        {
            return true;
        }
    }
}

// These replacements are linked only into the allocation test executable.
auto operator new(std::size_t sz) -> void*
{
    if (Current != nullptr && ++Current->attempts == Current->failAt)
    {
        const auto* probe = std::exchange(Current, nullptr);

        if (!probe->handler.get())
        {
            throw std::bad_alloc{};
        }

        probe->handler();
    }

    for (;;)
    {
        // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
        if (auto* block = std::malloc(sz == 0 ? 1 : sz))
        {
            return block;
        }

        const auto handler = std::get_new_handler();

        if (handler == nullptr)
        {
            throw std::bad_alloc{};
        }

        handler();
    }
}

auto operator delete(void* p) noexcept -> void
{
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    std::free(p);
}

auto operator delete(void* p, std::size_t /*size*/) noexcept -> void
{
    ::operator delete(p);
}
