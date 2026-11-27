// Tests of the Angle type of lens/core (header only).
#include <doctest/doctest.h>

#include <lens/core/Math.hpp>
#include <lens/core/Angle.hpp>

using namespace Lens;

TEST_CASE("an angle converts between degrees and radians")
{
    CHECK(Angle::degrees(180).radians() == doctest::Approx(pi));
    CHECK(Angle::radians(pi / 2).degrees() == doctest::Approx(90.0f));
    CHECK(Angle::degrees(90) + Angle::degrees(45) == Angle::degrees(135));
    CHECK((Angle::degrees(90) * 2.0f).degrees() == doctest::Approx(180.0f));
    CHECK((-Angle::degrees(30)).degrees() == doctest::Approx(-30.0f));
    CHECK(Angle::degrees(90) / Angle::degrees(45) == doctest::Approx(2.0f));
    CHECK(Angle::degrees(10) < Angle::degrees(20));
    CHECK(sin(Angle::degrees(90)) == doctest::Approx(1.0f));
    CHECK(cos(Angle::degrees(60)) == doctest::Approx(0.5f));
    CHECK(Angle{}.radians() == 0.0f);
    static_assert(Angle::degrees(180).radians() > 3.14f);
}
