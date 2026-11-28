#include "platform/files/Ktx2.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace Lens {

    namespace {

        constexpr std::array<uint8_t, 12> identifier = {0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A}; // «KTX 20»\r\n\x1A\n
        constexpr size_t headerEnd = 12 + 36 + 32; // the identifier, the header, the index of the sections
        constexpr size_t levelEntry = 24;

        // The Vulkan format numbers the file names its formats by.
        constexpr uint32_t vkAstc4x4Unorm = 157;
        constexpr uint32_t vkAstc4x4Srgb = 158;
        constexpr uint32_t vkAstc6x6Unorm = 165;
        constexpr uint32_t vkAstc6x6Srgb = 166;

        // The data format descriptor of the formats: a model (ASTC), the transfer function and the size of the block.
        constexpr uint32_t colorModelAstc = 162;
        constexpr uint32_t primariesBt709 = 1;
        constexpr uint32_t transferLinear = 1;
        constexpr uint32_t transferSrgb = 2;

        uint32_t toVkFormat(Rhi::Format format)
        {
            switch (format) {
                case Rhi::Format::Astc4x4Unorm: return vkAstc4x4Unorm;
                case Rhi::Format::Astc4x4Srgb: return vkAstc4x4Srgb;
                case Rhi::Format::Astc6x6Unorm: return vkAstc6x6Unorm;
                case Rhi::Format::Astc6x6Srgb: return vkAstc6x6Srgb;
                default: return 0;
            }
        }

        Rhi::Format fromVkFormat(uint32_t format)
        {
            switch (format) {
                case vkAstc4x4Unorm: return Rhi::Format::Astc4x4Unorm;
                case vkAstc4x4Srgb: return Rhi::Format::Astc4x4Srgb;
                case vkAstc6x6Unorm: return Rhi::Format::Astc6x6Unorm;
                case vkAstc6x6Srgb: return Rhi::Format::Astc6x6Srgb;
                default: return Rhi::Format::Undefined;
            }
        }

        bool isSrgb(Rhi::Format format)
        {
            return format == Rhi::Format::Astc4x4Srgb || format == Rhi::Format::Astc6x6Srgb;
        }

        uint32_t read32(const uint8_t* at)
        {
            uint32_t value = 0;
            std::memcpy(&value, at, 4); // the file is little endian, as every machine this runs on
            return value;
        }

        uint64_t read64(const uint8_t* at)
        {
            uint64_t value = 0;
            std::memcpy(&value, at, 8);
            return value;
        }

        void put32(std::vector<uint8_t>& out, uint32_t value)
        {
            const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
            out.insert(out.end(), bytes, bytes + 4);
        }

        void put64(std::vector<uint8_t>& out, uint64_t value)
        {
            const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
            out.insert(out.end(), bytes, bytes + 8);
        }

        uint64_t alignUp(uint64_t value, uint64_t alignment)
        {
            return (value + alignment - 1) / alignment * alignment;
        }

        // The basic data format descriptor for one ASTC block: 4 bytes of total size, 24 of header, one sample of 16.
        std::vector<uint8_t> dataFormatDescriptor(Rhi::Format format)
        {
            std::vector<uint8_t> dfd;
            const uint32_t block = Rhi::blockWidth(format);
            put32(dfd, 44);                       // dfdTotalSize
            put32(dfd, 0);                        // vendor Khronos (0), descriptor type basic (0)
            put32(dfd, 2 | (40u << 16));          // version 2, the block is 40 bytes
            put32(dfd, colorModelAstc | (primariesBt709 << 8) | ((isSrgb(format) ? transferSrgb : transferLinear) << 16)); // flags: alpha not premultiplied
            put32(dfd, (block - 1) | ((block - 1) << 8)); // the block's size in texels, less one, in each direction
            put32(dfd, Rhi::blockBytes(format)); // bytes of the first plane
            put32(dfd, 0);                        // the planes 4 to 7
            put32(dfd, 127u << 16);               // the sample: bit 0, 128 bits long, channel 0
            put32(dfd, 0);                        // its position
            put32(dfd, 0);                        // lower limit
            put32(dfd, 0xFFFFFFFFu);              // upper limit
            return dfd;
        }

    } // namespace

    CompressedImage parseKtx2(std::span<const uint8_t> bytes)
    {
        const auto fail = [](const std::string& why) { throw std::runtime_error("KTX2: " + why); };
        if (bytes.size() < headerEnd || !std::equal(identifier.begin(), identifier.end(), bytes.begin())) fail("not a KTX2 file");
        const uint8_t* header = bytes.data() + 12;
        CompressedImage image;
        image.format = fromVkFormat(read32(header));
        if (image.format == Rhi::Format::Undefined) fail("the format is not one of ASTC 4x4 and 6x6 (vkFormat " + std::to_string(read32(header)) + ")");
        image.width = read32(header + 8);
        image.height = read32(header + 12);
        const uint32_t depth = read32(header + 16);
        const uint32_t layers = read32(header + 20);
        const uint32_t faces = read32(header + 24);
        const uint32_t levelCount = read32(header + 28);
        const uint32_t supercompression = read32(header + 32);
        if (image.width == 0 || image.height == 0) fail("the picture has no size");
        if (depth > 1 || layers > 1 || faces != 1) fail("only one flat picture is supported (no volumes, arrays or cube maps)");
        if (supercompression != 0) fail("supercompression is not supported");
        if (levelCount == 0 || levelCount > 32) fail("the file does not hold its mip levels (levelCount " + std::to_string(levelCount) + ")");
        if (bytes.size() < headerEnd + static_cast<size_t>(levelCount) * levelEntry) fail("the level index is cut short");

        uint32_t width = image.width;
        uint32_t height = image.height;
        for (uint32_t level = 0; level < levelCount; ++level) {
            const uint8_t* entry = bytes.data() + headerEnd + static_cast<size_t>(level) * levelEntry;
            const uint64_t offset = read64(entry);
            const uint64_t length = read64(entry + 8);
            if (length != Rhi::levelBytes(image.format, width, height)) fail("level " + std::to_string(level) + " has not the size its format needs");
            if (offset > bytes.size() || length > bytes.size() - offset) fail("level " + std::to_string(level) + " is cut short");
            image.data.insert(image.data.end(), bytes.begin() + static_cast<std::ptrdiff_t>(offset), bytes.begin() + static_cast<std::ptrdiff_t>(offset + length));
            image.levels.push_back(length);
            width = std::max(width / 2, 1u);
            height = std::max(height / 2, 1u);
        }
        return image;
    }

    CompressedImage loadKtx2(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("Failed to open " + path.string());
        const std::streamsize size = file.tellg();
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(bytes.data()), size);
        if (!file) throw std::runtime_error("Failed to read " + path.string());
        try {
            return parseKtx2(bytes);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(path.string() + ": " + error.what());
        }
    }

    std::vector<uint8_t> writeKtx2(const CompressedImage& image)
    {
        if (toVkFormat(image.format) == 0) throw std::invalid_argument("writeKtx2 needs an ASTC format");
        if (image.width == 0 || image.height == 0 || image.levels.empty()) throw std::invalid_argument("writeKtx2 needs a size and at least one level");
        uint32_t width = image.width;
        uint32_t height = image.height;
        uint64_t total = 0;
        for (const uint64_t size : image.levels) {
            if (size != Rhi::levelBytes(image.format, width, height)) throw std::invalid_argument("writeKtx2: a level has not the size its format needs");
            total += size;
            width = std::max(width / 2, 1u);
            height = std::max(height / 2, 1u);
        }
        if (total != image.data.size()) throw std::invalid_argument("writeKtx2: the levels do not add up to the data");

        const std::vector<uint8_t> dfd = dataFormatDescriptor(image.format);
        const uint64_t levelCount = image.levels.size();
        const uint64_t dfdOffset = headerEnd + levelCount * levelEntry;
        const uint64_t dataStart = alignUp(dfdOffset + dfd.size(), 16);

        // The levels are stored from the smallest to the largest, each on a 16-byte boundary (the block size); the index lists them from the largest.
        std::vector<uint64_t> offsets(levelCount);
        uint64_t cursor = dataStart;
        for (size_t level = levelCount; level-- > 0;) {
            cursor = alignUp(cursor, 16);
            offsets[level] = cursor;
            cursor += image.levels[level];
        }

        std::vector<uint8_t> out(identifier.begin(), identifier.end());
        put32(out, toVkFormat(image.format));
        put32(out, 1); // typeSize: a block-compressed format
        put32(out, image.width);
        put32(out, image.height);
        put32(out, 0); // depth
        put32(out, 0); // layers
        put32(out, 1); // faces
        put32(out, static_cast<uint32_t>(levelCount));
        put32(out, 0); // no supercompression
        put32(out, static_cast<uint32_t>(dfdOffset));
        put32(out, static_cast<uint32_t>(dfd.size()));
        put32(out, 0); // no key/value data
        put32(out, 0);
        put64(out, 0); // no supercompression global data
        put64(out, 0);
        for (size_t level = 0; level < levelCount; ++level) {
            put64(out, offsets[level]);
            put64(out, image.levels[level]);
            put64(out, image.levels[level]); // uncompressed length: the same, nothing is supercompressed
        }
        out.insert(out.end(), dfd.begin(), dfd.end());
        out.resize(dataStart, 0);
        uint64_t sourceOffset = 0;
        std::vector<uint64_t> sourceOffsets(levelCount);
        for (size_t level = 0; level < levelCount; ++level) {
            sourceOffsets[level] = sourceOffset;
            sourceOffset += image.levels[level];
        }
        for (size_t level = levelCount; level-- > 0;) {
            out.resize(offsets[level], 0);
            out.insert(out.end(), image.data.begin() + static_cast<std::ptrdiff_t>(sourceOffsets[level]), image.data.begin() + static_cast<std::ptrdiff_t>(sourceOffsets[level] + image.levels[level]));
        }
        return out;
    }

    std::filesystem::path compressedSibling(const std::filesystem::path& picture)
    {
        std::filesystem::path sibling = picture;
        sibling.replace_extension(".ktx2");
        std::error_code ignored;
        return std::filesystem::is_regular_file(sibling, ignored) ? sibling : std::filesystem::path{};
    }

} // Lens
