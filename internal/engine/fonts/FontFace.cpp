#include "engine/fonts/FontFace.hpp"

#include <stb_truetype.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <stdexcept>

// The font file of the library, embedded by cmake/EmbedBinary.cmake.
namespace Lens::Internal {
    extern const unsigned char embeddedFontData[];
    extern const unsigned long embeddedFontDataSize;
}

namespace Lens::Internal {

    namespace {

        constexpr size_t largestFontFile = 64u * 1024u * 1024u;

        uint32_t big16(const unsigned char* at) { return (static_cast<uint32_t>(at[0]) << 8) | at[1]; }
        uint32_t big32(const unsigned char* at) { return (big16(at) << 16) | big16(at + 2); }

        // stb_truetype trusts the file: a table that reaches past its end is read past the end. So the table directory is checked here, before stb sees
        // the font: every table lies inside the file, and the tables that baking needs are there.
        void requireSoundTables(const unsigned char* data, size_t size, int offset, const std::string& name)
        {
            const auto fail = [&](const char* why) { throw std::runtime_error("The font '" + name + "' could not be read (" + why + ")"); };
            const size_t start = static_cast<size_t>(offset);
            if (size < start + 12) fail("the file is too short to be a font");
            const size_t tableCount = big16(data + start + 4);
            if (start + 12 + tableCount * 16 > size) fail("its list of tables is cut short");

            bool cmap = false, head = false, hhea = false, hmtx = false, maxp = false, glyf = false, loca = false, cff = false;
            for (size_t i = 0; i < tableCount; ++i) {
                const unsigned char* record = data + start + 12 + i * 16;
                const uint64_t tableStart = big32(record + 8);
                const uint64_t tableLength = big32(record + 12);
                if (tableStart + tableLength > size) fail("a table reaches past the end of the file");
                const std::string tag(reinterpret_cast<const char*>(record), 4);
                cmap |= tag == "cmap";
                head |= tag == "head";
                hhea |= tag == "hhea";
                hmtx |= tag == "hmtx";
                maxp |= tag == "maxp";
                glyf |= tag == "glyf";
                loca |= tag == "loca";
                cff |= tag == "CFF ";
            }
            if (!(cmap && head && hhea && hmtx && maxp && ((glyf && loca) || cff))) fail("a table that letters need is missing");
        }

    } // namespace

    FontFace::FontFace(Private, const unsigned char* data, size_t size, std::vector<unsigned char> owned, std::string name) :
        owned_(std::move(owned)), data_(owned_.empty() ? data : owned_.data()), size_(owned_.empty() ? size : owned_.size()), name_(std::move(name))
    {
        static std::atomic<uint64_t> next{1};
        id_ = next.fetch_add(1);
        offset_ = stbtt_GetFontOffsetForIndex(data_, 0);
        if (offset_ < 0) throw std::runtime_error("The font '" + name_ + "' could not be read (it must be a TrueType font, a .ttf file)");
        requireSoundTables(data_, size_, offset_, name_);
        stbtt_fontinfo info;
        if (stbtt_InitFont(&info, data_, offset_) == 0) {
            throw std::runtime_error("The font '" + name_ + "' could not be read (it must be a TrueType font, a .ttf file)");
        }
    }

    std::shared_ptr<const FontFace> FontFace::builtIn()
    {
        static const std::shared_ptr<const FontFace> face =
                std::make_shared<const FontFace>(Private{}, embeddedFontData, static_cast<size_t>(embeddedFontDataSize), std::vector<unsigned char>{}, "Roboto Mono");
        return face;
    }

    std::shared_ptr<const FontFace> FontFace::fromFile(const std::filesystem::path& path)
    {
        std::error_code error;
        const auto length = std::filesystem::file_size(path, error);
        if (error) throw std::runtime_error("The font file " + path.string() + " cannot be opened");
        if (length > largestFontFile) throw std::runtime_error("The font file " + path.string() + " is too big to be a font (more than 64 MB)");
        std::ifstream file(path, std::ios::binary);
        if (!file) throw std::runtime_error("The font file " + path.string() + " cannot be opened");
        std::vector<unsigned char> bytes(static_cast<size_t>(length));
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())); // in one go: a character at a time is very slow under sanitizers
        bytes.resize(static_cast<size_t>(file.gcount()));                                           // the file may have become shorter since its size was asked
        return fromBytes(std::move(bytes), path.stem().string());
    }

    std::shared_ptr<const FontFace> FontFace::fromBytes(std::vector<unsigned char> bytes, std::string name)
    {
        if (bytes.size() < 12) throw std::runtime_error("The font '" + name + "' could not be read (the file is too short to be a font)");
        return std::make_shared<const FontFace>(Private{}, nullptr, 0, std::move(bytes), std::move(name));
    }

} // Lens::Internal
