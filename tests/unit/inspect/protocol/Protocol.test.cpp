// Tests of the protocol's shared definitions: versions, roles, the error codes and their names, the limits, and 64-bit numbers as text.
#include <doctest/doctest.h>

#include <set>
#include "inspect/protocol/Protocol.hpp"

using namespace Lens::Internal::Inspect;

TEST_CASE("versions are read as major.minor and nothing else is a version")
{
    int major = -1, minor = -1;
    CHECK(parseVersion("1.0", major, minor));
    CHECK(major == 1);
    CHECK(minor == 0);
    CHECK(parseVersion("12.345", major, minor));
    CHECK(major == 12);
    CHECK(minor == 345);
    for (const char* bad : {"", "1", "1.", ".1", "1.x", "x.1", "1.0.0", "-1.0", "1.-1", "1 .0", " 1.0"}) {
        INFO(bad);
        CHECK_FALSE(parseVersion(bad, major, minor));
    }
}

TEST_CASE("the engine speaks at least one version, and every one it lists is well formed")
{
    REQUIRE_FALSE(supportedProtocols().empty());
    for (const std::string& version : supportedProtocols()) {
        int major = 0, minor = 0;
        CHECK(parseVersion(version, major, minor));
    }
}

TEST_CASE("a role has a name and a name has a role")
{
    Role role = Role::Observer;
    CHECK(roleFromName("controller", role));
    CHECK(role == Role::Controller);
    CHECK(roleFromName("observer", role));
    CHECK(role == Role::Observer);
    CHECK_FALSE(roleFromName("Controller", role));
    CHECK_FALSE(roleFromName("", role));
    CHECK(std::string(roleName(Role::Controller)) == "controller");
    CHECK(std::string(roleName(Role::Observer)) == "observer");
}

TEST_CASE("every error code has a name of its own, a number, and the JSON-RPC ones keep their numbers")
{
    std::set<std::string> names;
    std::set<int> numbers;
    for (const ErrorCode code : allErrorCodes()) {
        CHECK(names.insert(errorName(code)).second);
        CHECK(numbers.insert(static_cast<int>(code)).second);
    }
    CHECK(static_cast<int>(ErrorCode::ParseError) == -32700);
    CHECK(static_cast<int>(ErrorCode::InvalidRequest) == -32600);
    CHECK(static_cast<int>(ErrorCode::MethodNotFound) == -32601);
    CHECK(static_cast<int>(ErrorCode::BadParams) == -32602);
    for (const ErrorCode code : allErrorCodes()) {
        if (static_cast<int>(code) > 0) CHECK(static_cast<int>(code) >= 1000); // Lens' own codes start at 1000
    }
    CHECK(std::string(errorName(ErrorCode::Busy)) == "busy");
    CHECK(std::string(errorName(ErrorCode::Forbidden)) == "forbidden");
    CHECK(std::string(errorName(ErrorCode::TooLarge)) == "too_large");
    CHECK(std::string(errorName(ErrorCode::BadParams)) == "bad_params");
}

TEST_CASE("the default limits are the ones the protocol announces")
{
    const Limits limits;
    CHECK(limits.maxMessageBytes == 8u * 1024u * 1024u);
    CHECK(limits.maxPending == 16);
    CHECK(limits.maxBlobBytes == 8u * 1024u * 1024u);
    CHECK(limits.maxNesting >= 16);
}

TEST_CASE("64-bit numbers are text, written and read back exactly, even above 2^53, and bad text is refused")
{
    const uint64_t big = (1ull << 60) + 12345; // a double could not hold it
    CHECK(uint64Text(big) == "1152921504606859321");
    uint64_t back = 0;
    REQUIRE(parseUint64Text(uint64Text(big), back));
    CHECK(back == big);
    REQUIRE(parseUint64Text("18446744073709551615", back));
    CHECK(back == 18446744073709551615ull);
    CHECK(int64Text(-5) == "-5");
    for (const char* bad : {"", "-1", "1.5", "12a", " 1", "18446744073709551616", "0x10"}) {
        INFO(bad);
        CHECK_FALSE(parseUint64Text(bad, back));
    }
}
