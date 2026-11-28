// Tests of JsonFile.hpp: reading the JSON files that people write (settings, projects, scenes).
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <vector>
#include "data/TestResources.hpp"
#include "util/files/JsonFile.hpp"

using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // `fail` that throws what it was told, like the callers do, so the tests can see what was reported.
    [[noreturn]] void reportAsException(const std::string& problem)
    {
        throw std::runtime_error(problem);
    }

    std::string problemOf(const std::string& name, const std::string& content)
    {
        const auto path = writeTempFile(name, content);
        std::string problem;
        try {
            static_cast<void>(readJsonFile(path, reportAsException));
        } catch (const std::runtime_error& error) {
            problem = error.what();
        }
        std::filesystem::remove(path);
        return problem;
    }

} // namespace

TEST_CASE("a JSON object is read, and comments in it are allowed")
{
    const auto path = writeTempFile("jsonfile.json", "{ // a comment\n \"size\": 3, /* another */ \"name\": \"x\" }");
    const nlohmann::json root = readJsonFile(path, reportAsException);
    CHECK(root["size"] == 3);
    CHECK(root["name"] == "x");
    std::filesystem::remove(path);
}

TEST_CASE("a file that is missing, damaged or not an object is reported as a problem with the file")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(readJsonFile("/this/file/does/not/exist.json", reportAsException)), "cannot be opened", std::runtime_error);
    CHECK(problemOf("jsonfile_broken.json", "{ \"a\": ").find("is not valid JSON (") == 0);
    CHECK(problemOf("jsonfile_array.json", "[1, 2]") == "must contain a JSON object");
    CHECK(problemOf("jsonfile_number.json", "7") == "must contain a JSON object");
}
