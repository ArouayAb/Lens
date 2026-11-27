#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <lens/core/MathUtils.hpp>
#include <lens/core/Vec3.hpp>
#include <lens/core/Vec4.hpp>

namespace Lens {

    // A colour as four floats, each from 0 to 1: red, green, blue and alpha (opacity).
    // Operators work per channel, so `Color::red() * 0.5f` is a darker red and `a + b` adds light.
    //
    // Where the numbers come from matters: colours in files and on screen are usually sRGB (adjusted for how
    // eyes perceive brightness), lighting math wants linear values. Convert with toLinear() / toSrgb().
    struct Color {
        float r{0.0f};
        float g{0.0f};
        float b{0.0f};
        float a{1.0f};

        constexpr Color() = default;
        constexpr Color(float red, float green, float blue, float alpha = 1.0f) : r(red), g(green), b(blue), a(alpha) {}

        [[nodiscard]] static constexpr Color fromBytes(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha = 255)
        {
            return {red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f};
        }
        // 0xRRGGBB, for example Color::fromHex(0xFF8000) is orange.
        [[nodiscard]] static constexpr Color fromHex(uint32_t rgb, float alpha = 1.0f)
        {
            return fromBytes(static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb), 255).withAlpha(alpha);
        }

        [[nodiscard]] static constexpr Color black() { return {0.0f, 0.0f, 0.0f}; }
        [[nodiscard]] static constexpr Color white() { return {1.0f, 1.0f, 1.0f}; }
        [[nodiscard]] static constexpr Color red() { return {1.0f, 0.0f, 0.0f}; }
        [[nodiscard]] static constexpr Color green() { return {0.0f, 1.0f, 0.0f}; }
        [[nodiscard]] static constexpr Color blue() { return {0.0f, 0.0f, 1.0f}; }
        [[nodiscard]] static constexpr Color yellow() { return {1.0f, 1.0f, 0.0f}; }
        [[nodiscard]] static constexpr Color cyan() { return {0.0f, 1.0f, 1.0f}; }
        [[nodiscard]] static constexpr Color magenta() { return {1.0f, 0.0f, 1.0f}; }
        [[nodiscard]] static constexpr Color transparent() { return {0.0f, 0.0f, 0.0f, 0.0f}; }

        [[nodiscard]] constexpr Color withAlpha(float alpha) const { return {r, g, b, alpha}; }
        [[nodiscard]] constexpr Vec3 rgb() const { return {r, g, b}; }
        [[nodiscard]] constexpr Vec4 toVec4() const { return {r, g, b, a}; }

        // Rounds each channel to 0..255 (values outside 0..1 are clamped).
        [[nodiscard]] std::array<uint8_t, 4> toBytes() const
        {
            const auto convert = [](float channel) {
                const float clamped = channel < 0.0f ? 0.0f : (channel > 1.0f ? 1.0f : channel);
                return static_cast<uint8_t>(clamped * 255.0f + 0.5f);
            };
            return {convert(r), convert(g), convert(b), convert(a)};
        }

        // One channel from linear light to sRGB, and back. Alpha is never converted.
        [[nodiscard]] static float linearToSrgb(float linear)
        {
            return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
        }
        [[nodiscard]] static float srgbToLinear(float srgb)
        {
            return srgb <= 0.04045f ? srgb / 12.92f : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
        }
        [[nodiscard]] Color toSrgb() const { return {linearToSrgb(r), linearToSrgb(g), linearToSrgb(b), a}; }
        [[nodiscard]] Color toLinear() const { return {srgbToLinear(r), srgbToLinear(g), srgbToLinear(b), a}; }

        constexpr Color& operator+=(const Color& o) { r += o.r; g += o.g; b += o.b; a += o.a; return *this; }
        constexpr Color& operator-=(const Color& o) { r -= o.r; g -= o.g; b -= o.b; a -= o.a; return *this; }
        constexpr Color& operator*=(const Color& o) { r *= o.r; g *= o.g; b *= o.b; a *= o.a; return *this; }
        constexpr Color& operator*=(float s) { r *= s; g *= s; b *= s; a *= s; return *this; }

        friend constexpr Color operator+(Color x, const Color& y) { return x += y; }
        friend constexpr Color operator-(Color x, const Color& y) { return x -= y; }
        friend constexpr Color operator*(Color x, const Color& y) { return x *= y; }
        friend constexpr Color operator*(Color x, float s) { return x *= s; }
        friend constexpr Color operator*(float s, Color x) { return x *= s; }
        friend constexpr bool operator==(const Color&, const Color&) = default;
    };

} // Lens
