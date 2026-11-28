// Tests of GameRegistry: the game of the program, made known by LENS_GAME.
#include <doctest/doctest.h>

#include <lens/app/Game.hpp>
#include <string>
#include "engine/app/GameRegistry.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    int released = 0;

    class Dummy final : public Game {
    public:
        void release() override
        {
            ++released;
            delete this;
        }
    };

    Game* makeDummy()
    {
        return new Dummy;
    }

} // namespace

TEST_CASE("a program without a game has none")
{
    clearRegisteredGameType();
    CHECK(registeredGameType().factory == nullptr);
    CHECK(createRegisteredGame() == nullptr);
}

TEST_CASE("a registered game is made on request, and released by its own release()")
{
    clearRegisteredGameType();
    released = 0;
    REQUIRE(registerGameType("Dummy", &makeDummy));
    CHECK(registeredGameType().name == "Dummy");
    {
        const GamePtr game = createRegisteredGame();
        REQUIRE(game != nullptr);
        CHECK(released == 0);
    }
    CHECK(released == 1);
    clearRegisteredGameType();
}

TEST_CASE("a second registration replaces the first, and a registration needs a factory")
{
    clearRegisteredGameType();
    REQUIRE(registerGameType("First", &makeDummy));
    REQUIRE(registerGameType("Second", &makeDummy));
    CHECK(registeredGameType().name == "Second");

    CHECK_FALSE(registerGameType("None", nullptr));
    CHECK(registeredGameType().name == "Second"); // unchanged
    clearRegisteredGameType();
}
