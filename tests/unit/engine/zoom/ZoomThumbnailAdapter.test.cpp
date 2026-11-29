// Tests of ZoomThumbnailAdapter, what the analyze methods of the inspection server read from the engine: the thumbnails of the ring as copies, whether they are being made, and why they cannot be.
// Built only with the inspection server (LENS_INSPECT).
#include <doctest/doctest.h>

#if LENS_INSPECT

#include "engine/zoom/ZoomThumbnailAdapter.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Fixture {
        Telemetry core;
        ThumbnailRing ring{4 * thumbnailBytes};
        Topic* topic{&core.topics().add({thumbnailTopicName, SignalKind::Metric, "render", TelemetryMode::Watch})};

        void add(uint64_t frame, uint8_t value) { ring.add(frame, std::vector<uint8_t>(thumbnailBytes, value)); }
    };

} // namespace

TEST_CASE("a GPU engine with a renderer can make thumbnails, and says its grid and what it remembers")
{
    Fixture f;
    ZoomThumbnailAdapter host(f.ring, f.core, Backend::Vulkan);
    CHECK(host.unsupportedReason().empty());
    Zoom::ThumbnailInfo info = host.info();
    CHECK(info.columns == thumbnailColumns);
    CHECK(info.rows == thumbnailRows);
    CHECK(info.count == 0);
    CHECK_FALSE(info.oldest.has_value());
    CHECK_FALSE(info.on); // nothing runs until the engine is in Watch
    f.add(10, 1);
    f.add(11, 2);
    f.core.setMode(TelemetryMode::Watch);
    f.core.beginFrame(12); // the mode takes effect at the start of a frame
    info = host.info();
    CHECK(info.count == 2);
    CHECK(info.oldest == 10);
    CHECK(info.newest == 11);
    CHECK(info.on);
}

TEST_CASE("the null backend, and an engine without a renderer, give the reason thumbnails cannot be made")
{
    Fixture f;
    CHECK(ZoomThumbnailAdapter(f.ring, f.core, Backend::Null).unsupportedReason().find("null backend") != std::string::npos);
    Telemetry bare; // no renderer registered the topic
    ThumbnailRing ring;
    const ZoomThumbnailAdapter headless(ring, bare, Backend::Vulkan);
    CHECK(headless.unsupportedReason().find("headless") != std::string::npos);
    CHECK_FALSE(headless.info().on);
}

TEST_CASE("fetch copies the frames of a range, in order, and the copy does not change when the ring does")
{
    Fixture f;
    ZoomThumbnailAdapter host(f.ring, f.core, Backend::Vulkan);
    f.add(3, 30);
    f.add(4, 40);
    f.add(6, 60);
    const Zoom::ThumbnailSet set = host.fetch(4, 10);
    REQUIRE(set.frames.size() == 2);
    CHECK(set.frames[0] == 4);
    CHECK(set.frames[1] == 6);
    CHECK(set.columns == thumbnailColumns);
    CHECK(set.rows == thumbnailRows);
    CHECK(set.cellCount() == 64u * 36u);
    CHECK(set.grid(0)[0] == 40);
    CHECK(set.grid(1)[0] == 60);
    f.add(7, 70);
    f.add(8, 80);
    f.add(9, 90); // frames 3 and 4 are gone from the ring
    CHECK(set.grid(0)[0] == 40);
    CHECK(host.fetch(0, 5).frames.empty());
}

#endif
