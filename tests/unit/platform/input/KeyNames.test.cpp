// Tests of KeyNames: names for keys, and keys for names.
#include <doctest/doctest.h>

#include "platform/input/KeyNames.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("every key has a name that finds it again")
{
    for (size_t i = 0; i < static_cast<size_t>(Key::Count); ++i) {
        const auto key = static_cast<Key>(i);
        CHECK(keyFromName(keyName(key)) == key);
    }
    CHECK(keyFromName("f3") == Key::F3);      // any capitalisation
    CHECK(keyFromName("nonsense") == Key::Count);
    CHECK(keyName(Key::Count) == "none");
}

TEST_CASE("no two keys have the same name, and the keys added later have the names a file can use")
{
    for (size_t a = 0; a < static_cast<size_t>(Key::Count); ++a) {
        for (size_t b = a + 1; b < static_cast<size_t>(Key::Count); ++b) {
            INFO(keyName(static_cast<Key>(a)), " and ", keyName(static_cast<Key>(b)));
            CHECK(keyName(static_cast<Key>(a)) != keyName(static_cast<Key>(b)));
        }
    }
    CHECK(keyName(Key::Minus) == "Minus"); // spelled out: a file reads "key:Minus", and "-" would be a direction
    CHECK(keyName(Key::KpAdd) == "KpAdd");
    CHECK(keyName(Key::F13) == "F13");
    CHECK(keyName(Key::F24) == "F24");
    CHECK(keyFromName("grAveaccent") == Key::GraveAccent);
}
