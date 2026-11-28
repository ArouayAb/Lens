// End-to-end: a program started with the inspection options, driven through its socket by a tool, and the same options in a build that has no inspection server.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <thread>
#include "process/InspectClient.hpp"
#include "Programs.hpp"

using namespace LensTest;

TEST_CASE("--inspect-wait without --inspect is a usage error, in every build")
{
    const ProcessResult result = runProcess(Programs::hello, {"--headless", "--backend", "null", "--inspect-wait"});
    REQUIRE(result.started);
    CHECK(result.exitCode == 2);
    CHECK(matches(result.output, "--inspect-wait needs --inspect PATH"));
}

TEST_CASE("every program lists the inspection options in --help")
{
    const ProcessResult result = runProcess(Programs::hello, {"--help"});
    REQUIRE(result.started);
    CHECK(matches(result.output, "--inspect PATH"));
    CHECK(matches(result.output, "--inspect-wait"));
}

#if LENS_INSPECT

TEST_CASE("a program that waits at frame 0 is stepped and quit by a tool, and exits cleanly")
{
    SocketFolder folder;
    const std::string path = folder.socket();
    ProcessResult result;
    std::thread program([&] { result = runProcess(Programs::hello, {"--headless", "--backend", "null", "--inspect", path, "--inspect-wait"}); });
    for (int wait = 0; wait < 500 && !std::filesystem::exists(path); ++wait) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    REQUIRE(std::filesystem::exists(path));
    {
        InspectClient tool(path);
        tool.controller();
        CHECK(tool.call(R"({"id":2,"method":"session.state"})")["result"]["state"] == "paused");
        CHECK(tool.call(R"({"id":3,"method":"session.step","params":{"frames":5}})")["result"]["frame"] == "5");
        CHECK(tool.call(R"({"id":4,"method":"session.quit"})")["result"]["quitting"] == true);
    }
    program.join();
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK_FALSE(std::filesystem::exists(path)); // the socket is removed when the program ends
}

#else

TEST_CASE("a build without the inspection server says so and runs the program as usual")
{
    SocketFolder folder;
    const ProcessResult result = runProcess(Programs::hello, {"--headless", "--backend", "null", "--frames", "3", "--inspect", folder.socket()});
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "no inspection server"));
    CHECK_FALSE(std::filesystem::exists(folder.socket()));
}

#endif
