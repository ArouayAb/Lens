// Tests of EnumNames.hpp: the names of the values of an enumeration in settings files, project files and on the command line.
#include <doctest/doctest.h>

#include <string>
#include "engine/common/EnumNames.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // Every value of an enumeration has a name that gives the value back, and no two values share a name.
    template<typename Enum>
    void checkTable()
    {
        const auto& table = EnumNames<Enum>::table;
        for (size_t i = 0; i < table.size(); ++i) {
            CHECK(nameOf(table[i].value) == std::string(table[i].name));
            REQUIRE(valueOf<Enum>(table[i].name).has_value());
            CHECK(*valueOf<Enum>(table[i].name) == table[i].value);
            CHECK(isKnown(table[i].value));
            for (size_t j = i + 1; j < table.size(); ++j) {
                CHECK(std::string(table[i].name) != table[j].name);
            }
        }
    }

} // namespace

TEST_CASE("every enumeration with names has a name for each value, and the names are different")
{
    checkTable<VsyncMode>();
    checkTable<WindowMode>();
    checkTable<ToneMapper>();
    checkTable<ShadowQuality>();
    checkTable<Backend>();
}

TEST_CASE("the names are the ones written in files and on the command line")
{
    CHECK(std::string(nameOf(VsyncMode::LowLatency)) == "low-latency");
    CHECK(std::string(nameOf(WindowMode::Borderless)) == "borderless");
    CHECK(std::string(nameOf(ToneMapper::Aces)) == "aces");
    CHECK(std::string(nameOf(ShadowQuality::Medium)) == "medium");
    CHECK(std::string(nameOf(Backend::Vulkan)) == "vulkan");
}

TEST_CASE("a name that is not in the table gives nothing, and the case matters")
{
    CHECK_FALSE(valueOf<ToneMapper>("filmic").has_value());
    CHECK_FALSE(valueOf<ToneMapper>("ACES").has_value());
    CHECK_FALSE(valueOf<Backend>("").has_value());
}

TEST_CASE("a number that is not a value of the enumeration is not known, and is called by the fallback")
{
    const auto broken = static_cast<ToneMapper>(99);
    CHECK_FALSE(isKnown(broken));
    CHECK(std::string(nameOf(broken)) == "aces");
    CHECK(std::string(nameOf(static_cast<ShadowQuality>(99))) == "medium");
}

TEST_CASE("the choices for an error message list every name")
{
    CHECK(choicesOf<Backend>() == "auto, vulkan or null");
    CHECK(choicesOf<Backend>(true) == "\"auto\", \"vulkan\" or \"null\"");
    CHECK(choicesOf<ShadowQuality>() == "off, low, medium or high");
}
