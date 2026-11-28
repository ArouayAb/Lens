#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Lens::Internal {

    // A font file that was read and checked: the bytes of a TrueType font, which OverlayFont bakes into pictures at any size. The one inside the library
    // (Roboto Mono, see resources/fonts) is the default; a game can load its own (Assets::loadFont). Immutable, so it can be shared and outlive the asset that
    // made it: text that was written with a font that is released afterwards is still drawn.
    class FontFace {
    public:
        // The font of the library. One for the whole program.
        [[nodiscard]] static std::shared_ptr<const FontFace> builtIn();
        // A font from a .ttf file. Throws std::runtime_error if the file cannot be read or is not a font.
        [[nodiscard]] static std::shared_ptr<const FontFace> fromFile(const std::filesystem::path& path);
        // A font from the bytes of a .ttf file. Throws std::runtime_error if they are not a font that can be read.
        [[nodiscard]] static std::shared_ptr<const FontFace> fromBytes(std::vector<unsigned char> bytes, std::string name);

        // The bytes, and where the font starts in them (a file can hold several fonts; the first is used).
        [[nodiscard]] const unsigned char* data() const noexcept { return data_; }
        [[nodiscard]] size_t size() const noexcept { return size_; }
        [[nodiscard]] int offset() const noexcept { return offset_; }
        [[nodiscard]] const std::string& name() const noexcept { return name_; }
        // A number that no other font of this program has, and that is not used again: what a cache can use to know a font.
        [[nodiscard]] uint64_t id() const noexcept { return id_; }

        FontFace(const FontFace&) = delete;
        FontFace& operator=(const FontFace&) = delete;

    private:
        struct Private {}; // so that only the functions above can make one, with std::make_shared
    public:
        FontFace(Private, const unsigned char* data, size_t size, std::vector<unsigned char> owned, std::string name);

    private:
        std::vector<unsigned char> owned_; // empty for the font of the library, whose bytes are part of the program
        const unsigned char* data_;
        size_t size_;
        int offset_{0};
        std::string name_;
        uint64_t id_;
    };

} // Lens::Internal
