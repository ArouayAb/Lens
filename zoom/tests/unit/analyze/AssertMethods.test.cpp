// Tests of the assertions against a small fake engine: a region that stays quiet, the picture against a golden (with the heatmap of where it differs), a measured number within bounds, and that a failure is an
// error with its details and an event.
#include <doctest/doctest.h>

#include <map>
#include "FakeThumbnails.hpp"
#include "zoom/server/analyze/AnalyzeMethods.hpp"
#include "zoom/server/protocol/Framing.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/protocol/Schema.hpp"

using namespace Zoom;
using namespace ZoomTest;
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

    // Draws a picture where the pixel at (x, y) is grey `x + y` (mod 256), or, once `moved` is set, with one pixel changed; keeps goldens in a map.
    struct FakeFrames final : FrameHost {
        std::map<std::string, Image> goldens;
        std::string reason;
        bool moved{false};
        bool throwsOnLoad{false};
        uint32_t lastWidth{0};
        uint32_t lastHeight{0};

        std::string unsupportedReason() const override { return reason; }
        Image capture(uint32_t width, uint32_t height) override
        {
            lastWidth = width;
            lastHeight = height;
            Image image;
            image.width = width;
            image.height = height;
            for (uint32_t y = 0; y < height; ++y) {
                for (uint32_t x = 0; x < width; ++x) {
                    const uint8_t grey = static_cast<uint8_t>(x + y);
                    image.rgba.insert(image.rgba.end(), {grey, grey, grey, 255});
                }
            }
            if (moved) std::fill_n(image.rgba.begin() + 4 * (width + 1), 4, uint8_t{250});
            return image;
        }
        Size defaultSize() const override { return {64, 32}; }
        std::vector<uint8_t> encodePng(const Image& image) const override { return std::vector<uint8_t>(16 + image.rgba.size() / 16, 'P'); }
        std::optional<Image> loadGolden(const std::string& name) const override
        {
            if (throwsOnLoad) throw std::runtime_error("the file is damaged");
            const auto found = goldens.find(name);
            return found == goldens.end() ? std::nullopt : std::optional<Image>(found->second);
        }
        void saveGolden(const std::string& name, const Image& image) override { goldens[name] = image; }
        Json frameStats() const override { return Json::object(); }
    };

    struct Fixture {
        FakeSession session;
        FakeFrames frames;
        FakeThumbnails thumbnails;
        MethodTable table;
        std::vector<std::pair<std::string, Json>> events;

        Fixture()
        {
            thumbnails.frames = makeThumbnails(64, 36, 100, 160, [](uint64_t frame, uint32_t x, uint32_t y) { return static_cast<uint8_t>(frame >= 131 && x == 20 && y == 12 ? 220 : 30); });
            frames.goldens["lights-on"] = frames.capture(64, 32);
            registerAssertMethods(table, session, &thumbnails, &frames, [this](const std::string& kind, Json data) { events.emplace_back(kind, std::move(data)); });
        }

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

TEST_CASE("the assertions are registered, only assert.record changes anything, and the examples fit their schemas and the answers fit theirs")
{
    Fixture f;
    CHECK(f.table.list().size() == 4);
    for (const char* name : {"assert.stable", "assert.image", "assert.measure"}) {
        REQUIRE(f.table.find(name) != nullptr);
        CHECK(f.table.find(name)->info.role == Role::Observer);
    }
    CHECK(f.table.find("assert.record")->info.role == Role::Controller);
    const auto failures = checkExamples(f.table);
    for (const std::string& failure : failures) MESSAGE(failure);
    CHECK(failures.empty());
}

TEST_CASE("a host that is not given leaves out the methods that need it")
{
    FakeSession session;
    FakeFrames frames;
    FakeThumbnails thumbnails;
    MethodTable onlyThumbnails;
    registerAssertMethods(onlyThumbnails, session, &thumbnails, nullptr, {});
    CHECK(onlyThumbnails.list().size() == 1);
    MethodTable onlyFrames;
    registerAssertMethods(onlyFrames, session, nullptr, &frames, {});
    CHECK(onlyFrames.list().size() == 3);
    CHECK(onlyFrames.find("assert.stable") == nullptr);
}

TEST_CASE("assert.stable passes while the region is quiet, and fails with the biggest change, its frame, an event and the way to find the cell")
{
    Fixture f;
    const Json quiet = f.call("assert.stable", {{"maxDelta", 0.02}, {"region", {{"x", 0}, {"y", 0}, {"width", 10}, {"height", 10}}}}).result;
    CHECK(quiet["stable"] == true);
    CHECK(quiet["maxChange"] == doctest::Approx(0.0));
    CHECK(f.events.empty());

    const MethodError failed = f.refusal("assert.stable", {{"maxDelta", 0.0001}, {"region", {{"x", 20}, {"y", 12}, {"width", 1}, {"height", 1}}}});
    CHECK(failed.error().code == ErrorCode::AssertionFailed);
    CHECK(failed.error().data["frame"] == "131");
    CHECK(failed.error().data["stable"] == false);
    CHECK(std::string(failed.what()).find("131") != std::string::npos);
    REQUIRE(f.events.size() == 1);
    CHECK(f.events[0].first == "assertion");
    CHECK(f.events[0].second["method"] == "assert.stable");
    CHECK(f.events[0].second["frame"] == "120"); // the session's frame, when it was found
    CHECK(f.events[0].second["message"] == failed.what());
}

TEST_CASE("assert.stable looks at the range and the region asked, and refuses a region outside the grid")
{
    Fixture f;
    CHECK(f.call("assert.stable", {{"maxDelta", 0.1}, {"from", "100"}, {"to", "130"}}).result["stable"] == true); // before the light
    CHECK(f.refusal("assert.stable", {{"maxDelta", 0.1}, {"region", {{"x", 60}, {"y", 0}, {"width", 10}, {"height", 1}}}}).error().code == ErrorCode::BadParams);
    f.thumbnails.frames = {};
    CHECK(f.refusal("assert.stable", {{"maxDelta", 0.1}}).error().code == ErrorCode::Unsupported);
}

TEST_CASE("assert.record stores the picture under a name, and assert.image passes against it on a no-op rebuild")
{
    Fixture f;
    f.frames.goldens.clear();
    const Json recorded = f.call("assert.record", {{"golden", "scene"}, {"width", 40}, {"height", 24}}).result;
    CHECK(recorded["golden"] == "scene");
    CHECK(recorded["width"] == 40);
    REQUIRE(f.frames.goldens.count("scene") == 1);
    CHECK(f.frames.goldens["scene"].width == 40);
    const Json same = f.call("assert.image", {{"golden", "scene"}}).result;
    CHECK(same["same"] == true);
    CHECK(same["differing"] == 0);
    CHECK(f.frames.lastWidth == 40); // drawn at the golden's size
    CHECK(f.frames.lastHeight == 24);
    CHECK(f.events.empty());
}

TEST_CASE("assert.image fails when a pixel moved, with the count, the heatmap inside the error, and an event")
{
    Fixture f;
    f.frames.moved = true;
    const MethodError failed = f.refusal("assert.image", {{"golden", "lights-on"}});
    CHECK(failed.error().code == ErrorCode::AssertionFailed);
    CHECK(failed.error().data["same"] == false);
    CHECK(failed.error().data["differing"] == 1);
    CHECK(failed.error().data["pixels"] == 64 * 32);
    REQUIRE(failed.error().data["heatmap"].contains("data"));
    CHECK(failed.error().data["heatmap"]["mime"] == "image/png");
    CHECK(failed.error().data["heatmap"]["encoding"] == "base64");
    std::vector<uint8_t> png;
    CHECK(base64Decode(failed.error().data["heatmap"]["data"].get<std::string>(), png));
    CHECK(png.size() == failed.error().data["heatmap"]["size"].get<size_t>());
    REQUIRE(f.events.size() == 1);
    CHECK(f.events[0].second["method"] == "assert.image");
    CHECK(f.events[0].second["golden"] == "lights-on");
}

TEST_CASE("assert.image can leave out the heatmap, and a tolerance lets a small difference pass")
{
    Fixture f;
    f.frames.moved = true;
    const MethodError without = f.refusal("assert.image", {{"golden", "lights-on"}, {"heatmap", false}});
    CHECK(without.error().data["heatmap"].is_null());
    CHECK(f.call("assert.image", {{"golden", "lights-on"}, {"tolerance", {{"pixels", 1}}}}).result["same"] == true);
    CHECK(f.call("assert.image", {{"golden", "lights-on"}, {"tolerance", {{"channel", 255}}}}).result["same"] == true);
}

TEST_CASE("assert.image fails with the sizes when the picture is not the golden's size")
{
    Fixture f;
    const MethodError failed = f.refusal("assert.image", {{"golden", "lights-on"}, {"width", 32}, {"height", 32}});
    CHECK(failed.error().code == ErrorCode::AssertionFailed);
    CHECK(failed.error().data["actual"] == Json({{"width", 32}, {"height", 32}}));
    CHECK_FALSE(failed.error().data.contains("heatmap"));
}

TEST_CASE("assert.image and assert.record refuse a name that could leave the folder, a golden that is not there, and a golden that cannot be read")
{
    Fixture f;
    for (const char* bad : {"../x", "a/b", ".hidden", "", "x y"}) {
        CAPTURE(bad);
        CHECK(f.refusal("assert.image", {{"golden", bad}}).error().code == ErrorCode::BadParams);
        CHECK(f.refusal("assert.record", {{"golden", bad}}).error().code == ErrorCode::BadParams);
    }
    const MethodError missing = f.refusal("assert.image", {{"golden", "nothing-here"}});
    CHECK(missing.error().code == ErrorCode::BadParams);
    CHECK(std::string(missing.what()).find("assert.record") != std::string::npos);
    f.frames.throwsOnLoad = true;
    CHECK(f.refusal("assert.image", {{"golden", "lights-on"}}).error().code == ErrorCode::Internal);
    f.frames.throwsOnLoad = false;
    f.frames.reason = "this engine draws nothing";
    CHECK(f.refusal("assert.image", {{"golden", "lights-on"}}).error().code == ErrorCode::Unsupported);
    CHECK(f.refusal("assert.record", {{"golden", "new"}}).error().code == ErrorCode::Unsupported);
}

TEST_CASE("assert.measure passes inside its bounds and fails outside, saying the number and which bound")
{
    Fixture f;
    const Json rect = {{"x", 0}, {"y", 0}, {"width", 8}, {"height", 8}};
    const Json inside = f.call("assert.measure", {{"rect", rect}, {"space", "srgb"}, {"min", 0.0}, {"max", 0.2}}).result;
    CHECK(inside["value"].get<double>() > 0.0);
    CHECK(inside["frame"] == "120");
    const MethodError below = f.refusal("assert.measure", {{"rect", rect}, {"space", "srgb"}, {"min", 0.9}});
    CHECK(below.error().code == ErrorCode::AssertionFailed);
    CHECK(std::string(below.what()).find("below") != std::string::npos);
    CHECK(below.error().data["value"].get<double>() < 0.9);
    const MethodError above = f.refusal("assert.measure", {{"rect", rect}, {"space", "srgb"}, {"max", 0.001}, {"stat", "max"}});
    CHECK(std::string(above.what()).find("above") != std::string::npos);
    CHECK(f.events.size() == 2);
    CHECK(f.events[0].second["method"] == "assert.measure");
}

TEST_CASE("assert.measure refuses a call with no bound, with bounds that cannot hold, and a rect outside the picture")
{
    Fixture f;
    const Json rect = {{"x", 0}, {"y", 0}, {"width", 8}, {"height", 8}};
    CHECK(f.refusal("assert.measure", {{"rect", rect}}).error().code == ErrorCode::BadParams);
    CHECK(f.refusal("assert.measure", {{"rect", rect}, {"min", 0.5}, {"max", 0.1}}).error().code == ErrorCode::BadParams);
    CHECK(f.refusal("assert.measure", {{"rect", {{"x", 60}, {"y", 0}, {"width", 8}, {"height", 8}}}, {"min", 0.0}}).error().code == ErrorCode::BadParams);
    CHECK(f.events.empty()); // a wrong call is not a failed assertion
}
