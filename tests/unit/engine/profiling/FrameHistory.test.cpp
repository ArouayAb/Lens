// Tests of FrameHistory: the samples of the last frames, and the captures of the frames around a hitch.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include "engine/profiling/FrameHistory.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    constexpr double usual = 10.0;
    constexpr double slow = 100.0;

    // Adds frame number `frame` of `milliseconds`, with one scope named after the frame.
    void addFrame(FrameHistory& history, uint64_t frame, double milliseconds)
    {
        static std::vector<std::string> names; // the scope's name must outlive the history, as a literal would
        names.reserve(4096);
        names.push_back("frame " + std::to_string(frame));
        FrameSample sample;
        sample.frame = frame;
        sample.frameMs = milliseconds;
        ProfileScopeRecord scope;
        scope.name = names.back().c_str();
        scope.durationMs = milliseconds;
        history.add(sample, &scope, 1);
    }

    // `count` usual frames from number `first`.
    void addUsual(FrameHistory& history, uint64_t first, size_t count)
    {
        for (size_t i = 0; i < count; ++i) addFrame(history, first + i, usual);
    }

    std::vector<uint64_t> frameNumbers(const HitchCapture& capture)
    {
        std::vector<uint64_t> numbers;
        for (uint32_t i = 0; i < capture.frameCount; ++i) numbers.push_back(capture.frames[i].sample.frame);
        return numbers;
    }

} // namespace

TEST_CASE("the history keeps the samples of the last frames, oldest first, and forgets the older ones")
{
    FrameHistory history(4);
    for (uint64_t frame = 1; frame <= 6; ++frame) addFrame(history, frame, usual);
    REQUIRE(history.count() == 4);
    CHECK(history.at(0).frame == 3);
    CHECK(history.at(3).frame == 6);
    CHECK(history.at(0).scopeCount == 1);
}

TEST_CASE("a history that is not full yet holds what it was given")
{
    FrameHistory history(100);
    addFrame(history, 1, usual);
    addFrame(history, 2, usual);
    CHECK(history.count() == 2);
    CHECK(history.at(0).frame == 1);
}

TEST_CASE("changing the size keeps the newest samples that fit")
{
    FrameHistory history(10);
    for (uint64_t frame = 1; frame <= 8; ++frame) addFrame(history, frame, usual);

    history.setCapacity(3);
    REQUIRE(history.count() == 3);
    CHECK(history.at(0).frame == 6);
    CHECK(history.at(2).frame == 8);

    history.setCapacity(20); // growing keeps them too
    REQUIRE(history.count() == 3);
    addFrame(history, 9, usual);
    CHECK(history.count() == 4);
    CHECK(history.at(3).frame == 9);

    history.setCapacity(0); // at least one
    CHECK(history.count() == 1);
    CHECK(history.at(0).frame == 9);
}

TEST_CASE("a hitch is captured with the frames before it and the frames after it, with their scopes")
{
    FrameHistory history;
    addUsual(history, 1, 50);
    addFrame(history, 51, slow);
    CHECK(history.hitchCount() == 1);
    addUsual(history, 52, 10); // more than the capture waits for

    REQUIRE(history.hitchCount() == 1);
    const HitchCapture& capture = history.hitch(0);
    CHECK(capture.frame == 51);
    CHECK(capture.frameMs == doctest::Approx(slow));
    CHECK(capture.thresholdMs == doctest::Approx(20.0));
    CHECK(frameNumbers(capture) == std::vector<uint64_t>{46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56});
    CHECK(capture.hitchIndex == 5);
    CHECK(capture.frames[capture.hitchIndex].sample.hitch);
    CHECK(std::string(capture.frames[capture.hitchIndex].scopes[0].name) == "frame 51");
    CHECK(std::string(capture.frames[0].scopes[0].name) == "frame 46"); // each frame has its own scopes
    CHECK(std::string(capture.frames[10].scopes[0].name) == "frame 56");
    CHECK(history.at(history.count() - 11).hitch); // the sample in the history says so too
}

TEST_CASE("a hitch near the start has fewer frames before it, and a capture still waiting has fewer after")
{
    FrameHistory history;
    history.setHitchThreshold(50.0); // a fixed threshold finds a hitch with no warm-up
    addUsual(history, 1, 2);
    addFrame(history, 3, slow);
    addFrame(history, 4, usual);

    REQUIRE(history.hitchCount() == 1);
    const HitchCapture& capture = history.hitch(0);
    CHECK(frameNumbers(capture) == std::vector<uint64_t>{1, 2, 3, 4});
    CHECK(capture.hitchIndex == 2);
}

TEST_CASE("a hitch among the frames after another joins its capture, and the capture waits longer")
{
    FrameHistory history;
    addUsual(history, 1, 50);
    addFrame(history, 51, slow);
    addUsual(history, 52, 2);
    addFrame(history, 54, slow); // two frames after the first
    addUsual(history, 55, 10);

    REQUIRE(history.hitchCount() == 1);
    const HitchCapture& capture = history.hitch(0);
    CHECK(capture.frame == 51); // the first slow frame
    CHECK(frameNumbers(capture).front() == 46);
    CHECK(frameNumbers(capture).back() == 59); // five frames after the last slow frame
    CHECK(capture.frames[8].sample.hitch);     // frame 54
    CHECK(capture.frames[8].sample.frame == 54);
}

TEST_CASE("hitches further apart than the frames kept around them are separate captures")
{
    FrameHistory history;
    addUsual(history, 1, 50);
    addFrame(history, 51, slow);
    addUsual(history, 52, 20);
    addFrame(history, 72, slow);
    addUsual(history, 73, 10);

    REQUIRE(history.hitchCount() == 2);
    CHECK(history.hitch(0).frame == 51);
    CHECK(history.hitch(1).frame == 72);
    CHECK(history.hitch(1).frames[0].sample.frame == 67);
}

TEST_CASE("only the last hitches are kept")
{
    FrameHistory history;
    addUsual(history, 1, 50);
    uint64_t frame = 51;
    for (size_t hitch = 0; hitch < Profiler::maxHitches + 4; ++hitch) {
        addFrame(history, frame++, slow);
        addUsual(history, frame, 8);
        frame += 8;
    }
    REQUIRE(history.hitchCount() == Profiler::maxHitches);
    CHECK(history.hitch(0).frame == 51 + 4 * 9);
    CHECK(history.hitch(Profiler::maxHitches - 1).frame == 51 + (Profiler::maxHitches + 3) * 9);
}

TEST_CASE("a capture stays readable while later frames are added")
{
    FrameHistory history;
    addUsual(history, 1, 50);
    addFrame(history, 51, slow);
    const HitchCapture& capture = history.hitch(0);
    addUsual(history, 52, 3);
    CHECK(capture.frameCount == 9);
    CHECK(std::string(capture.frames[capture.hitchIndex].scopes[0].name) == "frame 51");
}
