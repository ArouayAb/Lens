// Tests of the capture and measure methods against a small fake engine: the picture and its part, the numbers measured from it, the errors with advice, the refusal where nothing is drawn, and the examples
// that the table checks against its schemas.
#include <doctest/doctest.h>

#include <cmath>
#include "zoom/server/capture/CaptureMethods.hpp"
#include "zoom/server/capture/Statistics.hpp"
#include "zoom/server/methods/MethodTable.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct FakeSession final : SessionHost {
        uint64_t frame() const override { return 120; }
        double time() const override { return 2.0; }
        double deltaTime() const override { return 1.0 / 60.0; }
        void setManualDelta(std::optional<double>) override {}
        void requestQuit() override {}
        bool quitRequested() const override { return false; }
        void keepAlive() override {}
        uint64_t hash(HashScope) const override { return 0; }
    };

    // Draws a picture where the pixel at (x, y) is (x mod 256, y mod 256, (x + y) mod 256, 255), at whatever size is asked.
    struct FakeFrames final : FrameHost {
        std::string reason;
        int captures{0};
        uint32_t lastWidth{0};
        uint32_t lastHeight{0};
        bool fails{false};
        std::string unsupportedReason() const override { return reason; }
        Image capture(uint32_t width, uint32_t height) override
        {
            ++captures;
            lastWidth = width;
            lastHeight = height;
            if (fails) throw std::runtime_error("the GPU is lost");
            Image image;
            image.width = width;
            image.height = height;
            for (uint32_t y = 0; y < height; ++y) {
                for (uint32_t x = 0; x < width; ++x) image.rgba.insert(image.rgba.end(), {static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(x + y), 255});
            }
            return image;
        }
        Size size{64, 32};
        Size defaultSize() const override { return size; }
        std::vector<uint8_t> encodePng(const Image& image) const override
        {
            std::vector<uint8_t> bytes = {0x89, 'P', 'N', 'G'};
            bytes.push_back(static_cast<uint8_t>(image.width));
            bytes.push_back(static_cast<uint8_t>(image.height));
            return bytes;
        }
        std::optional<Image> loadGolden(const std::string&) const override { return std::nullopt; }
        void saveGolden(const std::string&, const Image&) override {}
        Json frameStats() const override { return {{"drawCalls", 7}, {"fps", 60.0}}; }
    };

    struct Fixture {
        FakeSession session;
        FakeFrames frames;
        MethodTable table;
        Fixture() { registerCaptureMethods(table, session, frames); }

        HandlerResult call(const std::string& name, const Json& params = Json::object())
        {
            Request request;
            request.id = RequestId(1);
            request.method = name;
            request.params = params;
            CallContext context;
            return table.find(name)->handler(request, context);
        }
        MethodError refusal(const std::string& name, const Json& params = Json::object())
        {
            try {
                static_cast<void>(call(name, params));
            } catch (const MethodError& error) {
                return error;
            }
            FAIL("expected a refusal");
            return MethodError(ErrorCode::Internal, "");
        }
    };

} // namespace

TEST_CASE("the four methods are registered, they only read, and their examples fit their schemas and the answers fit theirs")
{
    Fixture f;
    CHECK(f.table.list().size() == 4);
    for (const char* name : {"capture.frame", "measure.pixel", "measure.region", "measure.frame"}) {
        REQUIRE(f.table.find(name) != nullptr);
        CHECK(f.table.find(name)->info.role == Role::Observer);
    }
    f.frames.size = {1280, 720}; // the examples are written for a window of this size
    const auto failures = checkExamples(f.table); // each handler runs on its example and answers in the shape of its result schema
    for (const std::string& failure : failures) MESSAGE(failure);
    CHECK(failures.empty());
}

TEST_CASE("a capture is a PNG of the size asked, with where it came from and the frame")
{
    Fixture f;
    const HandlerResult result = f.call("capture.frame", {{"width", 40}, {"height", 20}});
    CHECK(f.frames.lastWidth == 40);
    CHECK(f.frames.lastHeight == 20);
    CHECK(result.result["width"] == 40);
    CHECK(result.result["height"] == 20);
    CHECK(result.result["source"] == Json({{"width", 40}, {"height", 20}}));
    CHECK(result.result["frame"] == "120");
    CHECK(result.result["image"]["blob"] == 0);
    REQUIRE(result.blobs.size() == 1);
    CHECK(result.blobs[0].mime == "image/png");
    CHECK(result.blobs[0].bytes[1] == 'P');
    CHECK(result.blobs[0].bytes[4] == 40);
}

TEST_CASE("with no size asked the engine's default size is used")
{
    Fixture f;
    const HandlerResult result = f.call("capture.frame");
    CHECK(f.frames.lastWidth == 64);
    CHECK(f.frames.lastHeight == 32);
    CHECK(result.result["width"] == 64);
}

TEST_CASE("a big window is not drawn at its full size by default: the default fits a 1920 by 1080 box, keeping its shape")
{
    Fixture f;
    f.frames.size = {5120, 2880}; // a retina display
    CHECK(f.call("capture.frame").result["width"] == 1920);
    CHECK(f.call("capture.frame").result["height"] == 1080);
    f.frames.size = {2560, 2560}; // a square one: the height decides
    CHECK(f.call("capture.frame").result["width"] == 1080);
    CHECK(f.call("capture.frame").result["height"] == 1080);
    f.frames.size = {1600, 900}; // already small enough: unchanged
    CHECK(f.call("capture.frame").result["width"] == 1600);
    f.frames.size = {8, 8}; // a tiny one: never below the smallest picture
    CHECK(f.call("capture.frame").result["width"] == 16);
    f.frames.size = {4000, 100}; // a very wide one: the width decides, and the height does not go below the smallest
    const HandlerResult wide = f.call("capture.frame");
    CHECK(wide.result["width"] == 1920);
    CHECK(wide.result["height"] == 48);
}

TEST_CASE("the limits of a picture are the same in every schema, and an asked size is passed on as it is")
{
    Fixture f;
    for (const char* name : {"capture.frame", "measure.pixel", "measure.region"}) {
        const Json& properties = f.table.find(name)->info.paramsSchema["properties"];
        CHECK(properties["width"]["minimum"] == 16);
        CHECK(properties["width"]["maximum"] == 4096);
        CHECK(properties["height"]["minimum"] == 16);
        CHECK(properties["height"]["maximum"] == 4096);
    }
    static_cast<void>(f.call("capture.frame", {{"width", 4096}, {"height", 16}})); // the edges are allowed
    CHECK(f.frames.lastWidth == 4096);
    CHECK(f.frames.lastHeight == 16);
}

TEST_CASE("the edges of a picture are measurable: the last pixel, a region that ends exactly at the border, and the whole picture as a region")
{
    Fixture f; // the default picture is 64 by 32
    const HandlerResult last = f.call("measure.pixel", {{"x", 63}, {"y", 31}});
    CHECK(last.result["rgba"] == Json::array({63, 31, 94, 255}));
    CHECK(f.refusal("measure.pixel", {{"x", 63}, {"y", 32}}).error().code == ErrorCode::BadParams);
    CHECK(f.call("measure.region", {{"rect", {{"x", 60}, {"y", 28}, {"width", 4}, {"height", 4}}}}).result["count"] == 16);
    CHECK(f.refusal("measure.region", {{"rect", {{"x", 61}, {"y", 28}, {"width", 4}, {"height", 4}}}}).error().code == ErrorCode::BadParams);
    CHECK(f.call("measure.region", {{"rect", {{"x", 0}, {"y", 0}, {"width", 64}, {"height", 32}}}}).result["count"] == 64 * 32);
    const HandlerResult whole = f.call("capture.frame", {{"region", {{"x", 0}, {"y", 0}, {"width", 64}, {"height", 32}}}});
    CHECK(whole.result["width"] == 64);
    CHECK(whole.result["source"] == Json({{"width", 64}, {"height", 32}}));
}

TEST_CASE("the list of numbers to measure is bounded by how many numbers there are")
{
    Fixture f;
    const Json& stat = f.table.find("measure.region")->info.paramsSchema["properties"]["stat"];
    CHECK(stat["minItems"] == 1);
    CHECK(stat["maxItems"] == 5);
}

TEST_CASE("asking for the same number twice gives it once, and the names of the numbers are the keys")
{
    Fixture f;
    const HandlerResult result = f.call("measure.region", {{"rect", {{"x", 0}, {"y", 0}, {"width", 4}, {"height", 4}}}, {"stat", {"mean", "mean", "p99"}}});
    CHECK(result.result.contains("mean"));
    CHECK(result.result.contains("p99"));
    CHECK_FALSE(result.result.contains("max"));
}

TEST_CASE("a region of a capture is that part of the picture, and says the size of the whole")
{
    Fixture f;
    const HandlerResult result = f.call("capture.frame", {{"width", 64}, {"height", 32}, {"region", {{"x", 10}, {"y", 5}, {"width", 8}, {"height", 4}}}});
    CHECK(result.result["width"] == 8);
    CHECK(result.result["height"] == 4);
    CHECK(result.result["source"] == Json({{"width", 64}, {"height", 32}}));
    CHECK(result.blobs[0].bytes[4] == 8); // the picture that was encoded is the part, not the whole
}

TEST_CASE("a region outside the picture is refused with advice and the size of the picture")
{
    Fixture f;
    const MethodError error = f.refusal("capture.frame", {{"width", 64}, {"height", 32}, {"region", {{"x", 60}, {"y", 0}, {"width", 8}, {"height", 4}}}});
    CHECK(error.error().code == ErrorCode::BadParams);
    CHECK(std::string(error.what()).find("is not inside the picture, which is 64 by 32") != std::string::npos);
    CHECK(std::string(error.what()).find("bigger picture with width and height") != std::string::npos);
    CHECK(error.error().data["picture"] == Json({{"width", 64}, {"height", 32}}));
}

TEST_CASE("where nothing is drawn every picture method answers unsupported with the reason, and nothing is drawn")
{
    Fixture f;
    f.frames.reason = "this engine runs on the null backend";
    for (const char* name : {"capture.frame", "measure.region", "measure.pixel"}) {
        const MethodError error = f.refusal(name, std::string(name) == "measure.region" ? Json({{"rect", {{"x", 0}, {"y", 0}, {"width", 4}, {"height", 4}}}}) : std::string(name) == "measure.pixel" ? Json({{"x", 0}, {"y", 0}}) : Json::object());
        CHECK(error.error().code == ErrorCode::Unsupported);
        CHECK(std::string(error.what()) == "this engine runs on the null backend");
    }
    CHECK(f.frames.captures == 0);
    CHECK_NOTHROW(static_cast<void>(f.call("measure.frame"))); // the numbers of the engine need no picture
}

TEST_CASE("a picture that cannot be drawn is an internal error that says why")
{
    Fixture f;
    f.frames.fails = true;
    const MethodError error = f.refusal("capture.frame");
    CHECK(error.error().code == ErrorCode::Internal);
    CHECK(std::string(error.what()).find("the GPU is lost") != std::string::npos);
}

TEST_CASE("a pixel is read with its four channels and its brightness as encoded and as light")
{
    Fixture f;
    const HandlerResult result = f.call("measure.pixel", {{"x", 10}, {"y", 20}});
    CHECK(result.result["rgba"] == Json::array({10, 20, 30, 255}));
    CHECK(result.result["luma"].get<double>() == doctest::Approx(0.2126 * 10 / 255.0 + 0.7152 * 20 / 255.0 + 0.0722 * 30 / 255.0));
    CHECK(result.result["lumaLinear"].get<double>() == doctest::Approx(0.2126 * srgbToLinear(10) + 0.7152 * srgbToLinear(20) + 0.0722 * srgbToLinear(30)));
    CHECK(result.result["frame"] == "120");
    CHECK(f.refusal("measure.pixel", {{"x", 64}, {"y", 0}}).error().code == ErrorCode::BadParams); // just outside the default 64 by 32
}

TEST_CASE("a region is measured with the numbers asked for, on the channel and in the space asked for")
{
    Fixture f;
    const Json rect = {{"x", 0}, {"y", 0}, {"width", 4}, {"height", 1}}; // pixels (0..3, 0): red 0..3, green 0
    const HandlerResult all = f.call("measure.region", {{"rect", rect}, {"channel", "r"}, {"space", "srgb"}});
    CHECK(all.result["count"] == 4);
    CHECK(all.result["channel"] == "r");
    CHECK(all.result["space"] == "srgb");
    CHECK(all.result["min"].get<double>() == 0.0);
    CHECK(all.result["max"].get<double>() == doctest::Approx(3.0 / 255.0));
    CHECK(all.result["mean"].get<double>() == doctest::Approx(1.5 / 255.0));
    CHECK(all.result.contains("p50"));
    CHECK(all.result.contains("p99"));
    const HandlerResult some = f.call("measure.region", {{"rect", rect}, {"stat", {"max"}}});
    CHECK(some.result.contains("max"));
    CHECK_FALSE(some.result.contains("mean")); // only what was asked
    CHECK(some.result["channel"] == "luma");   // the defaults
    CHECK(some.result["space"] == "linear");
}

TEST_CASE("a region outside the picture is refused, and a bigger picture makes it fit")
{
    Fixture f;
    const Json rect = {{"x", 100}, {"y", 0}, {"width", 4}, {"height", 4}};
    CHECK(f.refusal("measure.region", {{"rect", rect}}).error().code == ErrorCode::BadParams);
    CHECK(f.call("measure.region", {{"rect", rect}, {"width", 128}, {"height", 64}}).result["count"] == 16);
}

TEST_CASE("the numbers of the frame are the engine's, with the frame they were read at")
{
    Fixture f;
    const HandlerResult result = f.call("measure.frame");
    CHECK(result.result["stats"]["drawCalls"] == 7);
    CHECK(result.result["frame"] == "120");
}
