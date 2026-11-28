// End-to-end: the programs that need neither a window nor a GPU, run as a user would run them.
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include "platform/files/ImageIO.hpp"
#include "Programs.hpp"

using namespace LensTest;
namespace fs = std::filesystem;

TEST_CASE("Collector runs 120 headless frames on the null backend and reports the round")
{
    const ProcessResult result = runProcess(Programs::collector, {"--headless", "--backend", "null", "--frames", "120"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "collect all 8 coins"));
    CHECK(matches(result.output, "Collector \\| Coins 0/8 \\| Lives 3")); // nobody played, so nothing was collected or lost
}

TEST_CASE("the hello program, one Entity class and a scene with no main, runs by itself and stops after the frames asked for")
{
    const ProcessResult result = runProcess(Programs::hello, {"--headless", "--backend", "null", "--frames", "10"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(result.output.empty()); // nothing to say, and nothing went wrong
}

TEST_CASE("every Lens program understands the options of the engine, and says so with --help")
{
    for (const auto& program : {Programs::hello, Programs::collector, Programs::demo, Programs::textures}) {
        const ProcessResult result = runProcess(program, {"--help"});
        INFO(program.string());
        REQUIRE(result.started);
        CHECK(result.exitCode == 0);
        for (const char* option : {"--project", "--headless", "--frames", "--settings", "--screenshot"}) CHECK(matches(result.output, option));
    }
}

TEST_CASE("the options of a game are listed after the engine's, and are refused by the programs that do not have them")
{
    const ProcessResult collector = runProcess(Programs::collector, {"--help"});
    CHECK(matches(collector.output, "Options of the game:[\\s\\S]*--seed N"));
    const ProcessResult hello = runProcess(Programs::hello, {"--seed", "3"});
    CHECK(hello.exitCode == 2); // a usage error
    CHECK(matches(hello.output, "Unknown option --seed"));
}

TEST_CASE("a Lens program can draw its first frames and save the picture itself, with the options of the engine")
{
    const std::filesystem::path picture = Programs::scratchFile("hello.png");
    const ProcessResult result = runProcess(Programs::hello, {"--headless", "--backend", "null", "--frames", "3", "--screenshot", picture.string(), "--fixed-time", "1"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    REQUIRE(std::filesystem::exists(picture));
    CHECK(Lens::loadImage(picture).width == 1280);
    std::filesystem::remove(picture);
}

TEST_CASE("Collector refuses an option it does not know, and says which")
{
    const ProcessResult result = runProcess(Programs::collector, {"--headless", "--no-such-option"});
    REQUIRE(result.started);
    CHECK(result.exitCode != 0);
    CHECK_FALSE(result.signaled);
    CHECK(matches(result.output, "--no-such-option"));
}

TEST_CASE("lens_inspect lists the entities of a scene file with their components")
{
    const ProcessResult result = runProcess(Programs::inspect, {LENS_RESOURCE_DIR "/scenes/demo.json"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "5 entities"));
    CHECK(matches(result.output, "- Sun\n[^\n]*\n    directional light"));
    CHECK(matches(result.output, "- Camera\n[^\n]*\n    camera fov 50 \\(active\\)\n    type: FlyCamera"));
    CHECK(matches(result.output, "- Floor"));
    CHECK(matches(result.output, "type: Orbit"));
    CHECK(matches(result.output, "type: Spin"));
}

TEST_CASE("lens_inspect lists the parts of a glTF model")
{
    const ProcessResult result = runProcess(Programs::inspect, {LENS_RESOURCE_DIR "/models/sample.gltf"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "3 entities")); // the root and two nodes
    CHECK(matches(result.output, "- Crate"));
    CHECK(matches(result.output, "- Pyramid"));
}

TEST_CASE("lens_inspect fails with a message that names the file when it is not there")
{
    const ProcessResult result = runProcess(Programs::inspect, {"/definitely/not/here.json"});
    REQUIRE(result.started);
    CHECK(result.exitCode != 0);
    CHECK_FALSE(result.signaled);
    CHECK(matches(result.output, "/definitely/not/here.json"));
}

TEST_CASE("lens_offscreen writes a picture of the requested size on the null backend")
{
    const fs::path picture = Programs::scratchFile("null.png");
    const ProcessResult result = runProcess(Programs::offscreen, {"--backend", "null", "--output", picture.string(), "--width", "64", "--height", "36"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    REQUIRE(fs::exists(picture));

    const Lens::ImageData image = Lens::loadImage(picture); // a real PNG: it decodes
    CHECK(image.width == 64);
    CHECK(image.height == 36);
    CHECK(image.pixels.size() == 64u * 36u * 4u);
    fs::remove(picture);
}

TEST_CASE("lens_offscreen refuses an option it does not know")
{
    const ProcessResult result = runProcess(Programs::offscreen, {"--backend", "null", "--bogus"});
    REQUIRE(result.started);
    CHECK(result.exitCode != 0);
    CHECK(matches(result.output, "--bogus"));
}

TEST_CASE("a Lens program records its run with the profiler and saves a table, a trace and a summary, with the options of the engine")
{
    const std::filesystem::path folder = Programs::scratchFile("profile");
    std::filesystem::remove_all(folder);
    const ProcessResult result = runProcess(Programs::collector, {"--headless", "--backend", "null", "--profile-out", folder.string(), "--profile-warmup", "10", "--profile-frames", "50"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "Profile of 50 frames saved to"));

    const auto read = [&](const char* name) {
        std::ifstream file(folder / name);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    };
    const std::string table = read("frames.csv");
    CHECK(std::count(table.begin(), table.end(), '\n') == 51); // the header and a row for each frame
    CHECK(matches(read("trace.json"), "\"name\":\"Physics events\""));
    const std::string summary = read("summary.json");
    CHECK(matches(summary, "\"frames\": 50"));
    CHECK(matches(summary, "\"name\": \"Update\""));
    CHECK(matches(summary, "\"onePercentLow\""));
    std::filesystem::remove_all(folder);
}

namespace {

    // Runs the stress program headless on the null backend and saves its profile into `folder`.
    ProcessResult recordStress(const std::filesystem::path& folder, const std::vector<std::string>& more = {})
    {
        std::vector<std::string> arguments{"--headless", "--backend", "null", "--cubes", "200", "--bodies", "20", "--lights", "4", "--profile-out", folder.string(), "--profile-frames", "40"};
        arguments.insert(arguments.end(), more.begin(), more.end());
        return runProcess(Programs::stress, arguments);
    }

} // namespace

TEST_CASE("the stress program builds its scene from the options, and says what they are with --help")
{
    const ProcessResult help = runProcess(Programs::stress, {"--help"});
    CHECK(help.exitCode == 0);
    for (const char* option : {"--cubes", "--lights", "--bodies", "--seed", "--no-sky"}) CHECK(matches(help.output, option));

    const std::filesystem::path folder = Programs::scratchFile("stress");
    std::filesystem::remove_all(folder);
    const ProcessResult result = recordStress(folder, {"--seed", "7", "--no-sky"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "Profile of 40 frames saved to"));
    std::ifstream file(folder / "summary.json");
    const std::string summary((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    CHECK(matches(summary, "\"name\": \"Stress: animate\"")); // the game timed its own code
    std::filesystem::remove_all(folder);

    const ProcessResult wrong = runProcess(Programs::stress, {"--cubes", "many"});
    CHECK(wrong.exitCode == 2);
}

namespace {

    // A summary with just what the tool needs: a frame time, a GPU and a setting.
    std::filesystem::path writeSummary(const std::string& name, double averageMs, const std::string& gpu = "GPU A", double gpuMs = 4.0)
    {
        const std::filesystem::path folder = Programs::scratchFile(name);
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        std::ofstream(folder / "summary.json") << "{ \"engine\": \"0.2.0\", \"backend\": \"vulkan\", \"gpu\": \"" << gpu << "\", \"settings\": { \"graphics\": { \"msaa\": 4 } }, "
                                               << "\"frames\": 100, \"gpuMs\": " << gpuMs << ", \"drawCalls\": 1000, \"triangles\": 12000, \"frameMs\": { \"average\": " << averageMs << ", \"median\": " << averageMs << ", \"onePercentLow\": " << averageMs * 1.5 << " } }";
        return folder;
    }

} // namespace

TEST_CASE("the compare tool passes a run against itself, and a recorded run is one it can read")
{
    const std::filesystem::path first = Programs::scratchFile("compare_first");
    std::filesystem::remove_all(first);
    REQUIRE(recordStress(first).exitCode == 0);

    const ProcessResult same = runProcess(Programs::profileCompare, {first.string(), (first / "summary.json").string()}); // a folder and a file both work
    REQUIRE(same.started);
    CHECK(same.exitCode == 0);
    CHECK(matches(same.output, "frameMs.average"));
    CHECK(matches(same.output, "scope: "));
    CHECK(matches(same.output, "ok: no gated number rose"));
    std::filesystem::remove_all(first);
}

TEST_CASE("the compare tool exits with 1 when a gated number rose too much, 0 when it did not, and says what changed")
{
    const std::filesystem::path before = writeSummary("compare_before", 10.0);
    const std::filesystem::path slower = writeSummary("compare_slower", 15.0);
    const std::filesystem::path faster = writeSummary("compare_faster", 5.0);

    const ProcessResult worse = runProcess(Programs::profileCompare, {before.string(), slower.string()});
    CHECK(worse.exitCode == 1);
    CHECK(matches(worse.output, "REGRESSED"));
    CHECK(matches(worse.output, "\\+50\\.0%"));
    CHECK(matches(worse.output, "FAILED"));

    CHECK(runProcess(Programs::profileCompare, {before.string(), faster.string()}).exitCode == 0);
    CHECK(runProcess(Programs::profileCompare, {before.string(), slower.string(), "--max-regress", "60"}).exitCode == 0); // within a looser limit
    CHECK(runProcess(Programs::profileCompare, {before.string(), slower.string(), "--gate", "gpuMs"}).exitCode == 0);      // frame time is not gated now

    for (const auto& folder : {before, slower, faster}) std::filesystem::remove_all(folder);
}

TEST_CASE("the compare tool notes another GPU and fails for it only when asked to, with 3, and unreadable or wrong input is 2")
{
    const std::filesystem::path before = writeSummary("compare_gpu_a", 10.0, "GPU A");
    const std::filesystem::path other = writeSummary("compare_gpu_b", 10.0, "GPU B");

    const ProcessResult noted = runProcess(Programs::profileCompare, {before.string(), other.string()});
    CHECK(noted.exitCode == 0);
    CHECK(matches(noted.output, "note: gpu differs: GPU A / GPU B"));
    CHECK(runProcess(Programs::profileCompare, {before.string(), other.string(), "--strict-setup"}).exitCode == 3);

    // The same drawing, and a GPU that took twice as long: the machine was not the same, and --strict-setup says so with the same exit code.
    const std::filesystem::path drifted = writeSummary("compare_drifted", 10.0, "GPU A", /*gpuMs=*/9.0);
    const std::filesystem::path steady = writeSummary("compare_steady", 10.0, "GPU A", /*gpuMs=*/4.0);
    const ProcessResult drift = runProcess(Programs::profileCompare, {steady.string(), drifted.string()});
    CHECK(drift.exitCode == 0);
    CHECK(matches(drift.output, "the machine was in another state"));
    CHECK(runProcess(Programs::profileCompare, {steady.string(), drifted.string(), "--strict-setup"}).exitCode == 3);
    for (const auto& folder : {drifted, steady}) std::filesystem::remove_all(folder);

    CHECK(runProcess(Programs::profileCompare, {before.string(), (before / "nothing").string()}).exitCode == 2);
    CHECK(runProcess(Programs::profileCompare, {before.string(), other.string(), "--gate", "nonsense"}).exitCode == 2);
    CHECK(runProcess(Programs::profileCompare, {"only-one"}).exitCode == 2);
    const ProcessResult help = runProcess(Programs::profileCompare, {"--help"});
    CHECK(help.exitCode == 0);
    CHECK(matches(help.output, "Exit code"));

    for (const auto& folder : {before, other}) std::filesystem::remove_all(folder);
}
