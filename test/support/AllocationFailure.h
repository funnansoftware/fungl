#ifndef FUNGL_TEST_SUPPORT_ALLOCATION_FAILURE_H
#define FUNGL_TEST_SUPPORT_ALLOCATION_FAILURE_H

import std;

namespace test
{
    // Count scalar allocations on the calling thread.
    [[nodiscard]] auto CountAllocations(const std::function<void()>& operation) -> std::size_t;

    // At the chosen allocation, disarm and either throw or run the handler
    // and retry. Report whether bad_alloc escaped the operation.
    [[nodiscard]] auto ThrowsBadAlloc(const std::function<void()>& operation, std::size_t failAt = 1, const std::function<void()>& handler = {})
        -> bool;
}

#endif
