// Tests of KeyNames: names for keys, and keys for names.
#include <doctest/doctest.h>

#include "platform/KeyNames.hpp"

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
