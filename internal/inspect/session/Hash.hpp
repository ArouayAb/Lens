#pragma once

#include <bit>
#include <cstdint>
#include <string_view>

namespace Lens::Internal::Inspect {

    // A 64-bit FNV-1a hash of what is fed to it, in order. It is for telling that two states are the same (session.hash), not for security: the same numbers in the same order always give the same value,
    // on every run and every machine of the same kind. A float is hashed by its bits, with -0 as 0 and every NaN as one, so that two states that compare equal hash equal.
    class Hasher {
    public:
        void bytes(const void* data, size_t size) noexcept
        {
            const auto* p = static_cast<const unsigned char*>(data);
            for (size_t i = 0; i < size; ++i) state_ = (state_ ^ p[i]) * prime;
        }
        void u64(uint64_t value) noexcept
        {
            for (int shift = 0; shift < 64; shift += 8) state_ = (state_ ^ static_cast<unsigned char>(value >> shift)) * prime;
        }
        void f32(float value) noexcept
        {
            if (value == 0.0f) value = 0.0f; // -0 and 0 are equal
            const uint32_t bits = value != value ? 0x7fc00000u : std::bit_cast<uint32_t>(value);
            u64(bits);
        }
        void text(std::string_view value) noexcept
        {
            u64(value.size()); // so that "ab","c" and "a","bc" differ
            bytes(value.data(), value.size());
        }
        [[nodiscard]] uint64_t value() const noexcept { return state_; }

    private:
        static constexpr uint64_t prime = 1099511628211ull;
        uint64_t state_{14695981039346656037ull};
    };

} // Lens::Internal::Inspect
