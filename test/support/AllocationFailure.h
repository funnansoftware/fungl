#pragma once

import std;

namespace test
{
    // Count scalar allocations on the calling thread.
    [[nodiscard]] auto CountAllocations(const std::function<void()>& operation) -> std::size_t;

    // MSVC's debug iterators allocate a proxy for every new container, also in noexcept
    // constructors. Failing that allocation terminates instead of throwing.
    [[nodiscard]] auto NewContainersAllocate() -> bool;

    // At the chosen allocation, disarm and either throw or run the handler
    // and retry. Report whether bad_alloc escaped the operation.
    [[nodiscard]] auto ThrowsBadAlloc(const std::function<void()>& operation, std::size_t failAt = 1, const std::function<void()>& handler = {})
        -> bool;
}
