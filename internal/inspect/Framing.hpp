#pragma once

#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Lens::Internal::Inspect {

    // How messages are cut out of the bytes of a connection and put back in (decision #153: one JSON object per line). It is an interface so that another framing (length-prefixed, with binary blobs) can
    // be added later without changing a method, a handler or a schema (decision #154).
    class Framing {
    public:
        virtual ~Framing() = default;

        // What bytes read from the connection held: the messages that are complete (each one JSON text), and how many were refused for being longer than the limit (they are skipped, not cut).
        struct Chunk {
            std::vector<std::string> messages;
            size_t oversized{0};
        };
        [[nodiscard]] virtual Chunk feed(std::span<const uint8_t> bytes) = 0;

        // The bytes to write for one message.
        [[nodiscard]] virtual std::string frame(std::string_view message) const = 0;
    };

    // One message per line. A line ends at a newline (a carriage return before it is dropped); empty lines are skipped. A line longer than `maxMessageBytes` is discarded up to its newline and counted.
    class LineFraming final : public Framing {
    public:
        explicit LineFraming(size_t maxMessageBytes) : maxMessageBytes_(maxMessageBytes) {}

        [[nodiscard]] Chunk feed(std::span<const uint8_t> bytes) override;
        [[nodiscard]] std::string frame(std::string_view message) const override;

    private:
        size_t maxMessageBytes_;
        std::string pending_;     // the start of a line that has not ended yet
        bool discarding_{false};  // inside a line that was too long: everything up to its newline is thrown away
    };

    // An attachment of a result (an image): bytes and what they are. A handler returns blobs next to its result and never sees how they travel.
    struct Blob {
        std::string mime;
        std::vector<uint8_t> bytes;
    };

    // How blobs go into a response. Version 0 writes them as base64 text in the response (`blobs`); a later encoder may send the bytes raw. `capabilities().blobs` in `hello` lists the encoders that exist.
    class BlobEncoder {
    public:
        virtual ~BlobEncoder() = default;
        [[nodiscard]] virtual const char* name() const = 0;
        // The description of blob number `index` for the `blobs` list of a response.
        [[nodiscard]] virtual nlohmann::json describe(const Blob& blob, size_t index) const = 0;
    };

    class Base64BlobEncoder final : public BlobEncoder {
    public:
        [[nodiscard]] const char* name() const override { return "base64"; }
        [[nodiscard]] nlohmann::json describe(const Blob& blob, size_t index) const override;
    };

    [[nodiscard]] std::string base64Encode(std::span<const uint8_t> bytes);
    // False for text that is not valid base64 (used by tests and clients).
    [[nodiscard]] bool base64Decode(std::string_view text, std::vector<uint8_t>& bytes);

} // Lens::Internal::Inspect
