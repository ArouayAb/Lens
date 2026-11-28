#include "util/diagnostics/AllocationCounter.hpp"

#include <atomic>

#if LENS_COUNT_ALLOCATIONS
#include <cstdlib>
#include <new>
#endif

namespace Lens::Internal {

#if LENS_COUNT_ALLOCATIONS

    namespace {

        // Relaxed: the numbers are read to be looked at, not to order anything.
        std::atomic<uint64_t> allocationCalls{0};
        std::atomic<uint64_t> allocatedBytes{0};

    } // namespace

    bool allocationsAreCounted()
    {
        return true;
    }

    AllocationTotals allocationTotals()
    {
        return {allocationCalls.load(std::memory_order_relaxed), allocatedBytes.load(std::memory_order_relaxed)};
    }

    void noteAllocation(size_t bytes)
    {
        allocationCalls.fetch_add(1, std::memory_order_relaxed);
        allocatedBytes.fetch_add(bytes, std::memory_order_relaxed);
    }

#else

    bool allocationsAreCounted()
    {
        return false;
    }

    AllocationTotals allocationTotals()
    {
        return {};
    }

    void noteAllocation(size_t)
    {
    }

#endif

} // Lens::Internal

#if LENS_COUNT_ALLOCATIONS

// The replacement operators, at global scope as the language wants. They are hidden like the rest of the library (-fvisibility=hidden), so only the library's own calls reach them.
namespace {

    void* allocate(std::size_t size, std::size_t alignment)
    {
        Lens::Internal::noteAllocation(size);
        const std::size_t wanted = size != 0 ? size : 1; // new of nothing still gives a unique address
        for (;;) {
            void* memory = nullptr;
#if defined(_WIN32)
            memory = _aligned_malloc(wanted, alignment);
#else
            if (alignment <= alignof(std::max_align_t)) {
                memory = std::malloc(wanted);
            } else if (posix_memalign(&memory, alignment, wanted) != 0) {
                memory = nullptr;
            }
#endif
            if (memory != nullptr) return memory;
            const std::new_handler handler = std::get_new_handler();
            if (handler == nullptr) throw std::bad_alloc();
            handler();
        }
    }

    void release(void* memory) noexcept
    {
#if defined(_WIN32)
        _aligned_free(memory);
#else
        std::free(memory);
#endif
    }

} // namespace

void* operator new(std::size_t size) { return allocate(size, alignof(std::max_align_t)); }
void* operator new[](std::size_t size) { return allocate(size, alignof(std::max_align_t)); }
void* operator new(std::size_t size, std::align_val_t alignment) { return allocate(size, static_cast<std::size_t>(alignment)); }
void* operator new[](std::size_t size, std::align_val_t alignment) { return allocate(size, static_cast<std::size_t>(alignment)); }

void operator delete(void* memory) noexcept { release(memory); }
void operator delete[](void* memory) noexcept { release(memory); }
void operator delete(void* memory, std::size_t) noexcept { release(memory); }
void operator delete[](void* memory, std::size_t) noexcept { release(memory); }
void operator delete(void* memory, std::align_val_t) noexcept { release(memory); }
void operator delete[](void* memory, std::align_val_t) noexcept { release(memory); }
void operator delete(void* memory, std::size_t, std::align_val_t) noexcept { release(memory); }
void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept { release(memory); }

#endif
