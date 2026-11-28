// Tests of Device: what every graphics backend promises. The same checks run against the null backend and, where there is a GPU,
// against Vulkan, so a backend that drifts from the interface is caught.
#include <doctest/doctest.h>

#include <type_traits>
#include <vector>
#include "rhi/Device.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace LensTest;

namespace {

    void checkTheContract(Device& device)
    {
        CHECK_FALSE(device.name().empty());

        // Every device can anti-alias with one sample, and offers no more anisotropy than a number of at least one.
        CHECK((device.sampleCounts() & 1u) != 0);
        CHECK(device.maxAnisotropy() >= 1.0f);

        // Buffers have the size they were asked for, and use memory that is given back.
        const uint64_t before = device.memoryUsage().used;
        {
            const auto buffer = device.createBuffer({4096, BufferUsage::Vertex, MemoryKind::GpuOnly}, nullptr);
            CHECK(buffer->size() == 4096);
            CHECK(device.memoryUsage().used >= before + 4096);
        }
        CHECK(device.memoryUsage().used <= before + 4096);

        // Textures know their size, and a full mip chain halves down to one pixel.
        const std::vector<uint8_t> pixels(16 * 8 * 4, 128);
        const auto texture = device.createTexture({16, 8, Format::Rgba8Srgb, 0, {}}, pixels.data());
        CHECK(texture->extent() == Extent{16, 8});
        CHECK(texture->mipLevels() == fullMipChain(16, 8));

        // Offscreen targets draw and give the picture back at the size they have.
        const auto target = device.createOffscreenTarget({12, 6});
        CHECK(target->extent() == Extent{12, 6});
        CHECK(target->framesInFlight() >= 1);
        CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering({{0.2f, 0.4f, 0.6f, 1.0f}, 1.0f});
        commands->endRendering();
        target->endFrame();
        const ImageData image = target->readback();
        CHECK(image.width == 12);
        CHECK(image.height == 6);
        CHECK(image.pixels.size() == 12 * 6 * 4);

        // The ceiling of anisotropy can be changed and a ceiling below one is refused.
        CHECK_NOTHROW(device.setAnisotropyCeiling(1.0f));
        CHECK_NOTHROW(device.setAnisotropyCeiling(device.maxAnisotropy()));
        CHECK_THROWS(device.setAnisotropyCeiling(0.0f));

        // Compressed textures: the plain formats are always supported, and a device that supports ASTC makes a texture of it from levels given in blocks.
        CHECK(device.supportsFormat(Format::Rgba8Srgb));
        if (device.supportsFormat(Format::Astc4x4Srgb)) {
            CompressedTextureDesc desc;
            desc.width = 16;
            desc.height = 8;
            desc.format = Format::Astc4x4Srgb;
            std::vector<uint8_t> data;
            for (uint32_t w = 16, h = 8; w >= 1 && h >= 1; w /= 2, h /= 2) {
                desc.levels.push_back(levelBytes(desc.format, w, h));
                data.resize(data.size() + desc.levels.back(), 0x5A);
            }
            const auto compressed = device.createCompressedTexture(desc, data.data());
            REQUIRE(compressed != nullptr);
            CHECK(compressed->extent() == Extent{16, 8});
            CHECK(compressed->mipLevels() == desc.levels.size());
            CHECK(compressed->format() == Format::Astc4x4Srgb);

            CompressedTextureDesc wrongSize = desc;
            wrongSize.levels[0] += 16;
            CHECK_THROWS(static_cast<void>(device.createCompressedTexture(wrongSize, data.data())));
            CompressedTextureDesc notCompressed = desc;
            notCompressed.format = Format::Rgba8Srgb;
            CHECK_THROWS(static_cast<void>(device.createCompressedTexture(notCompressed, data.data())));
            CompressedTextureDesc noLevels = desc;
            noLevels.levels.clear();
            CHECK_THROWS(static_cast<void>(device.createCompressedTexture(noLevels, data.data())));
            CHECK_THROWS(static_cast<void>(device.createCompressedTexture(desc, nullptr)));
        }

        CHECK_NOTHROW(device.waitIdle());
    }

} // namespace

TEST_CASE("the null backend keeps the promises of the device interface")
{
    Null::NullDevice device;
    checkTheContract(device);
}

TEST_CASE("the Vulkan backend keeps the promises of the device interface")
{
    REQUIRE_VULKAN_DEVICE(device);
    checkTheContract(*device);
}

TEST_CASE("a device belongs to nobody else: it cannot be copied or moved")
{
    CHECK_FALSE(std::is_copy_constructible_v<Device>);
    CHECK_FALSE(std::is_move_constructible_v<Device>);
    CHECK(std::has_virtual_destructor_v<Device>);
}
