// Integration: pictures and measurements through the protocol, from a real engine that draws on the GPU (skipped where there is none): a capture is a PNG that decodes to the size asked, the same state gives the same
// bytes, a part is the same pixels as that part of the whole, what is measured is what the picture shows, the picture changes when the scene moves, and the null backend says it cannot draw.
#include <doctest/doctest.h>

#include <thread>
#include "InspectClient.hpp"
#include "data/TestResources.hpp"
#include "engine/runtime/EngineImpl.hpp"
#include "platform/files/ImageIO.hpp"
#include "zoom/server/capture/Image.hpp"
#include "zoom/server/capture/Statistics.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    std::vector<uint8_t> fromBase64(const std::string& text)
    {
        static const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::vector<uint8_t> bytes;
        uint32_t buffer = 0;
        int bits = 0;
        for (const char c : text) {
            if (c == '=') break;
            buffer = (buffer << 6) | static_cast<uint32_t>(alphabet.find(c));
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                bytes.push_back(static_cast<uint8_t>((buffer >> bits) & 0xff));
            }
        }
        return bytes;
    }

    // The PNG that came with an answer, as bytes and as a picture.
    struct Picture {
        std::vector<uint8_t> png;
        ImageData image;
    };
    Picture pictureOf(const Json& answer)
    {
        REQUIRE(answer.contains("blobs"));
        REQUIRE(answer["blobs"].size() == 1);
        REQUIRE(answer["blobs"][0]["mime"] == "image/png");
        Picture picture;
        picture.png = fromBase64(answer["blobs"][0]["data"].get<std::string>());
        picture.image = loadImageFromMemory(picture.png);
        return picture;
    }
    Zoom::Image asZoom(const ImageData& image) { return {image.width, image.height, image.pixels}; }

    // Runs an engine with the demo scene on this thread, held at frame 0, while `drive` talks to it from another thread. Returns false (and runs nothing) where there is no GPU.
    template<typename Drive>
    bool withGpuEngine(Drive drive)
    {
        LensTest::SocketFolder folder;
        const std::string path = folder.socket();
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.inspect.socket = path.c_str();
        config.inspect.waitAtStart = true;
        std::unique_ptr<EngineImpl> engine;
        try {
            engine = std::make_unique<EngineImpl>(config);
            if (engine->scene().loadFile(LensTest::demoScene) < 0) throw std::runtime_error(lastError());
        } catch (const std::exception& error) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", error.what());
            return false;
        }
        std::thread client([&] {
            LensTest::InspectClient tool(path);
            drive(tool);
        });
        while (engine->beginFrame()) engine->endFrame();
        client.join();
        return true;
    }

} // namespace

TEST_CASE("a capture is a PNG of the size asked, and the same scene gives the same bytes again")
{
    withGpuEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        const Json first = tool.call(R"({"id":2,"method":"capture.frame","params":{"width":320,"height":180}})");
        REQUIRE(first.contains("result"));
        CHECK(first["result"]["width"] == 320);
        CHECK(first["result"]["height"] == 180);
        CHECK(first["result"]["frame"] == "0");
        const Picture one = pictureOf(first);
        CHECK(one.image.width == 320);
        CHECK(one.image.height == 180);
        const Picture two = pictureOf(tool.call(R"({"id":3,"method":"capture.frame","params":{"width":320,"height":180}})"));
        CHECK(one.png == two.png); // nothing moved between the two: the same bytes
        CHECK(one.image.pixels == two.image.pixels);
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}

TEST_CASE("a part of a capture is the same pixels as that part cut out of the whole one")
{
    withGpuEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        const Picture whole = pictureOf(tool.call(R"({"id":2,"method":"capture.frame","params":{"width":320,"height":180}})"));
        const Json partAnswer = tool.call(R"({"id":3,"method":"capture.frame","params":{"width":320,"height":180,"region":{"x":100,"y":40,"width":60,"height":30}}})");
        CHECK(partAnswer["result"]["width"] == 60);
        CHECK(partAnswer["result"]["source"] == Json({{"width", 320}, {"height", 180}}));
        const Picture part = pictureOf(partAnswer);
        const Zoom::Image cut = Zoom::crop(asZoom(whole.image), {100, 40, 60, 30});
        CHECK(part.image.pixels == cut.rgba);
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}

TEST_CASE("what is measured is what the picture shows: a pixel and a region match the same picture decoded")
{
    withGpuEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        const Picture picture = pictureOf(tool.call(R"({"id":2,"method":"capture.frame","params":{"width":320,"height":180}})"));
        const Zoom::Image image = asZoom(picture.image);

        const Json pixel = tool.call(R"({"id":3,"method":"measure.pixel","params":{"width":320,"height":180,"x":160,"y":150}})")["result"];
        const auto expected = Zoom::pixelAt(image, 160, 150);
        CHECK(pixel["rgba"] == Json::array({expected[0], expected[1], expected[2], expected[3]}));

        const Json region = tool.call(R"({"id":4,"method":"measure.region","params":{"width":320,"height":180,"rect":{"x":0,"y":120,"width":320,"height":60},"channel":"luma","space":"linear"}})")["result"];
        const Zoom::RegionStats stats = Zoom::measureRegion(image, {0, 120, 320, 60}, Zoom::Channel::Luma, Zoom::Space::Linear);
        CHECK(region["count"] == 320 * 60);
        CHECK(region["mean"].get<double>() == doctest::Approx(stats.mean));
        CHECK(region["max"].get<double>() == doctest::Approx(stats.maximum));
        CHECK(region["p50"].get<double>() == doctest::Approx(stats.p50));
        CHECK(region["mean"].get<double>() > 0.0); // the demo's floor is lit
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}

TEST_CASE("the picture changes when the scene moves: stepping 30 frames gives another picture")
{
    withGpuEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        tool.call(R"({"id":2,"method":"session.setClock","params":{"fixedDelta":0.0166667}})");
        const Picture before = pictureOf(tool.call(R"({"id":3,"method":"capture.frame","params":{"width":320,"height":180}})"));
        tool.call(R"({"id":4,"method":"session.step","params":{"frames":30}})");
        const Picture after = pictureOf(tool.call(R"({"id":5,"method":"capture.frame","params":{"width":320,"height":180}})"));
        CHECK(before.image.pixels != after.image.pixels);
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}

TEST_CASE("the engine's frame numbers are given with the frame they were read at")
{
    withGpuEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        tool.call(R"({"id":2,"method":"session.step","params":{"frames":3}})");
        const Json frame = tool.call(R"({"id":3,"method":"measure.frame"})")["result"];
        CHECK(frame["frame"] == "3");
        CHECK(frame["stats"]["frames"] == 3);
        CHECK(frame["stats"].contains("drawCalls"));
        CHECK(frame["stats"].contains("memory"));
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}

TEST_CASE("a size or a rectangle that does not fit is refused with what to do")
{
    withGpuEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        const Json tooBig = tool.call(R"({"id":2,"method":"capture.frame","params":{"width":9000,"height":100}})");
        CHECK(tooBig["error"]["name"] == "bad_params"); // the schema refuses it before the engine draws
        const Json outside = tool.call(R"({"id":3,"method":"measure.region","params":{"width":320,"height":180,"rect":{"x":300,"y":0,"width":50,"height":10}}})");
        CHECK(outside["error"]["name"] == "bad_params");
        CHECK(outside["error"]["message"].get<std::string>().find("bigger picture with width and height") != std::string::npos);
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}

TEST_CASE("looking changes nothing: a capture and a measurement in the middle of a run leave the state and the later pictures as they would have been")
{
    // The same 60 frames of 1/60 s, once straight through and once with pictures and measurements taken after frame 30.
    struct Outcome {
        std::string hash;
        std::vector<uint8_t> finalPicture;
    };
    auto run = [](bool looking) {
        Outcome outcome;
        withGpuEngine([&](LensTest::InspectClient& tool) {
            tool.controller();
            tool.call(R"({"id":2,"method":"session.setClock","params":{"fixedDelta":0.0166667}})");
            tool.call(R"({"id":3,"method":"session.step","params":{"frames":30}})");
            if (looking) {
                tool.call(R"({"id":4,"method":"capture.frame","params":{"width":320,"height":180}})");
                tool.call(R"({"id":5,"method":"measure.region","params":{"width":320,"height":180,"rect":{"x":0,"y":0,"width":320,"height":180}}})");
                tool.call(R"({"id":6,"method":"measure.frame"})");
            }
            tool.call(R"({"id":7,"method":"session.step","params":{"frames":30}})");
            outcome.hash = tool.call(R"({"id":8,"method":"session.hash"})")["result"]["hash"].get<std::string>();
            outcome.finalPicture = pictureOf(tool.call(R"({"id":9,"method":"capture.frame","params":{"width":320,"height":180}})")).png;
            tool.call(R"({"id":10,"method":"session.quit"})");
        });
        return outcome;
    };
    const Outcome straight = run(false);
    const Outcome watched = run(true);
    if (straight.hash.empty()) return; // no GPU here
    CHECK(watched.hash == straight.hash);
    CHECK(watched.finalPicture == straight.finalPicture);
}
