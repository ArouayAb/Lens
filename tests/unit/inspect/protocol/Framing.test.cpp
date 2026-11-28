// Tests of the framing and the blobs: lines are cut out of any split of the bytes, long lines are skipped and counted without losing the next one, base64 round-trips for every length, and the blob
// encoder describes what a client needs.
#include <doctest/doctest.h>

#include <random>
#include "inspect/protocol/Framing.hpp"

using namespace Lens::Internal::Inspect;

namespace {
    std::vector<uint8_t> bytesOf(const std::string& text) { return {text.begin(), text.end()}; }
}

TEST_CASE("a line is a message, in whatever pieces the bytes arrive")
{
    const std::string all = "one\ntwo\r\n\n\nthree\n";
    for (size_t piece = 1; piece <= all.size(); ++piece) {
        LineFraming framing(100);
        std::vector<std::string> messages;
        const std::vector<uint8_t> data = bytesOf(all);
        for (size_t at = 0; at < data.size(); at += piece) {
            const auto chunk = framing.feed({data.data() + at, std::min(piece, data.size() - at)});
            for (const auto& message : chunk.messages) messages.push_back(message);
            CHECK(chunk.oversized == 0);
        }
        INFO(piece);
        REQUIRE(messages.size() == 3); // empty lines are skipped, the carriage return is dropped
        CHECK(messages[0] == "one");
        CHECK(messages[1] == "two");
        CHECK(messages[2] == "three");
    }
}

TEST_CASE("a line that has not ended yet is kept for the next bytes, and is not a message")
{
    LineFraming framing(100);
    CHECK(framing.feed(bytesOf("abc")).messages.empty());
    const auto chunk = framing.feed(bytesOf("def\nrest"));
    REQUIRE(chunk.messages.size() == 1);
    CHECK(chunk.messages[0] == "abcdef");
    CHECK(framing.feed(bytesOf("\n")).messages[0] == "rest");
}

TEST_CASE("a line longer than the limit is skipped up to its newline and counted once, and the next line is read")
{
    LineFraming framing(10);
    const auto chunk = framing.feed(bytesOf("0123456789ABCDEFGHIJ\nok\n"));
    CHECK(chunk.oversized == 1);
    REQUIRE(chunk.messages.size() == 1);
    CHECK(chunk.messages[0] == "ok");
    // A line of exactly the limit is a message.
    LineFraming exact(10);
    const auto fits = exact.feed(bytesOf("0123456789\n"));
    CHECK(fits.oversized == 0);
    REQUIRE(fits.messages.size() == 1);
    // A long line that comes in pieces is still counted once.
    LineFraming pieces(4);
    size_t counted = 0;
    for (const char* part : {"abcdef", "ghij", "klm\n", "ok\n"}) counted += pieces.feed(bytesOf(part)).oversized;
    CHECK(counted == 1);
}

TEST_CASE("framing a message adds one newline")
{
    const LineFraming framing(100);
    CHECK(framing.frame("{\"a\":1}") == "{\"a\":1}\n");
}

TEST_CASE("random bytes in random pieces never produce a message longer than the limit and never crash")
{
    std::mt19937 random(5);
    LineFraming framing(64);
    for (int i = 0; i < 2000; ++i) {
        std::vector<uint8_t> data(random() % 200);
        for (uint8_t& byte : data) byte = static_cast<uint8_t>(random() % 12 == 0 ? '\n' : random());
        const auto chunk = framing.feed(data);
        for (const auto& message : chunk.messages) {
            CHECK(message.size() <= 64);
            CHECK(message.find('\n') == std::string::npos);
        }
    }
}

TEST_CASE("base64 matches the known examples, and round-trips every length and every byte value")
{
    const auto encode = [](const std::string& text) { return base64Encode(bytesOf(text)); };
    CHECK(encode("") == "");
    CHECK(encode("f") == "Zg==");
    CHECK(encode("fo") == "Zm8=");
    CHECK(encode("foo") == "Zm9v");
    CHECK(encode("foob") == "Zm9vYg==");
    CHECK(encode("fooba") == "Zm9vYmE=");
    CHECK(encode("foobar") == "Zm9vYmFy");
    for (size_t length = 0; length < 70; ++length) {
        std::vector<uint8_t> data(length);
        for (size_t i = 0; i < length; ++i) data[i] = static_cast<uint8_t>(i * 37 + length);
        std::vector<uint8_t> back;
        REQUIRE(base64Decode(base64Encode(data), back));
        CHECK(back == data);
    }
    std::vector<uint8_t> all(256);
    for (size_t i = 0; i < 256; ++i) all[i] = static_cast<uint8_t>(i);
    std::vector<uint8_t> back;
    REQUIRE(base64Decode(base64Encode(all), back));
    CHECK(back == all);
}

TEST_CASE("text that is not base64 is refused")
{
    std::vector<uint8_t> out;
    for (const char* bad : {"Zg=", "Zg", "Z===", "Zm9v!", "Zm=v", "=Zg=", "Zg==Zg==", "Zg =="}) {
        INFO(bad);
        CHECK_FALSE(base64Decode(bad, out));
    }
}

TEST_CASE("the base64 blob encoder describes a blob with its id, type, size and data, and has a name")
{
    const Base64BlobEncoder encoder;
    CHECK(std::string(encoder.name()) == "base64");
    const Blob blob{"image/png", {1, 2, 3, 4}};
    const nlohmann::json described = encoder.describe(blob, 3);
    CHECK(described["id"] == 3);
    CHECK(described["mime"] == "image/png");
    CHECK(described["encoding"] == "base64");
    CHECK(described["size"] == 4);
    CHECK(described["data"] == "AQIDBA==");
}
