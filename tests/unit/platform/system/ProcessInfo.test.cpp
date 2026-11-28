// Tests of ProcessInfo: what the operating system says about this program.
#include <doctest/doctest.h>

#include <cmath>
#include "platform/system/ProcessInfo.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the operating system reports memory and CPU time of this program")
{
    CHECK(processMemoryBytes() > 1'000'000); // a running program uses more than a megabyte
    const double before = processCpuSeconds();
    volatile double sink = 0.0;
    for (int i = 0; i < 5'000'000; ++i) sink = sink + std::sqrt(static_cast<double>(i));
    CHECK(processCpuSeconds() >= before);
}
