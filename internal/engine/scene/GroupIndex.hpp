#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Lens::Internal {

    // Numbers the distinct pairs of keys it is shown: the first pair gets 0, the next new one 1, and a pair seen before gets the number it had. It is how the draws of a frame are grouped (by the
    // mesh and the material of each object), and it is made for being used again every frame: clear() forgets everything in a step that does not depend on how much was there, and the table keeps
    // its room, so a frame that groups no more than the one before it allocates nothing. Not for threads.
    // A key for a pointer and a small number, for the pairs of GroupIndex: the pointer's 48 low bits and the number above them (what is drawn is grouped by mesh, material and the level of detail).
    [[nodiscard]] inline uint64_t keyOf(const void* pointer, size_t small) noexcept
    {
        return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(pointer)) ^ (static_cast<uint64_t>(small) << 56);
    }

    class GroupIndex {
    public:
        GroupIndex() { slots_.resize(initialSlots); }

        // Forgets every pair. The next one is group 0 again.
        void clear()
        {
            ++stamp_;
            count_ = 0;
            if (stamp_ == 0) { // the stamp went round (after four thousand million clears): every slot would look new, so they are all made old
                for (Slot& slot : slots_) slot.stamp = 0;
                stamp_ = 1;
            }
        }

        // The number of the pair (a, b): the one it has, or the next free one if it is new. `isNew` says which.
        [[nodiscard]] uint32_t groupOf(uint64_t a, uint64_t b, bool& isNew)
        {
            if ((count_ + 1) * 2 > slots_.size()) grow();
            size_t index = hash(a, b) & (slots_.size() - 1);
            for (;;) {
                Slot& slot = slots_[index];
                if (slot.stamp != stamp_) {
                    slot = {a, b, static_cast<uint32_t>(count_), stamp_};
                    isNew = true;
                    return static_cast<uint32_t>(count_++);
                }
                if (slot.a == a && slot.b == b) {
                    isNew = false;
                    return slot.group;
                }
                index = (index + 1) & (slots_.size() - 1);
            }
        }

        // How many different pairs there have been since the last clear().
        [[nodiscard]] size_t count() const noexcept { return count_; }

    private:
        struct Slot {
            uint64_t a{0};
            uint64_t b{0};
            uint32_t group{0};
            uint32_t stamp{0}; // belongs to the current frame only if it equals the table's stamp
        };

        static constexpr size_t initialSlots = 64;

        [[nodiscard]] static size_t hash(uint64_t a, uint64_t b) noexcept
        {
            uint64_t h = a * 0x9E3779B97F4A7C15ull;
            h ^= (b + 0x7F4A7C15ull) * 0xC2B2AE3D27D4EB4Full;
            h ^= h >> 32;
            h *= 0x9E3779B97F4A7C15ull;
            h ^= h >> 29;
            return static_cast<size_t>(h);
        }

        // Twice the room, and every pair of this frame put in again.
        void grow()
        {
            std::vector<Slot> old = std::move(slots_);
            slots_.assign(old.size() * 2, Slot{});
            for (const Slot& slot : old) {
                if (slot.stamp != stamp_) continue;
                size_t index = hash(slot.a, slot.b) & (slots_.size() - 1);
                while (slots_[index].stamp == stamp_) index = (index + 1) & (slots_.size() - 1);
                slots_[index] = slot;
            }
        }

        std::vector<Slot> slots_;
        size_t count_{0};
        uint32_t stamp_{1};
    };

} // Lens::Internal
