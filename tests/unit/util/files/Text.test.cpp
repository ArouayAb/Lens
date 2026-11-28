// Tests of Text.hpp: texts that the public interface may leave null.
#include <doctest/doctest.h>

#include "util/files/Text.hpp"

using namespace Lens::Internal;

TEST_CASE("a null text is the empty text, and any other is itself")
{
    CHECK(textOf(nullptr).empty());
    CHECK(textOf("") .empty());
    CHECK(textOf("mesh") == "mesh");
}
