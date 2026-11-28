// Tests of DeveloperWindow: the small window interface of the developer tools.
#include <doctest/doctest.h>

#include <type_traits>
#include "platform/window/DeveloperWindow.hpp"
#include "platform/window/GlfwWindow.hpp"

using namespace Lens::Internal;

TEST_CASE("the real window can be given to the developer tools")
{
    static_assert(std::is_base_of_v<DeveloperWindow, GlfwWindow>);
    CHECK(std::is_convertible_v<GlfwWindow*, DeveloperWindow*>);
}
