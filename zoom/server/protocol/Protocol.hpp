#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The inspection protocol: how a client talks to a running engine to see and drive it (GitHub epic #4, core ticket #165). This file is what every part of it agrees on: the version, the roles,
// the error codes and the limits. It knows nothing about sockets, the scene or the renderer.
namespace Zoom {

    // The versions of the protocol this engine speaks, newest first. Within a major version a change only adds (methods, optional fields, events); the protocol is experimental until 1.0 (decision #160).
    [[nodiscard]] const std::vector<std::string>& supportedProtocols();

    // The place of a version text ("1.0") in the order of versions; false if it is not of the form major.minor.
    [[nodiscard]] bool parseVersion(std::string_view text, int& major, int& minor);

    // What a connection may do: an observer only reads, the controller may also change the state of the engine (decision #155).
    enum class Role { Observer, Controller };
    [[nodiscard]] const char* roleName(Role role) noexcept;
    [[nodiscard]] bool roleFromName(std::string_view name, Role& role) noexcept;

    // The codes of errors. The first four are JSON-RPC's own; the others are Lens', from 1000.
    enum class ErrorCode : int {
        ParseError = -32700,
        InvalidRequest = -32600,
        MethodNotFound = -32601,
        BadParams = -32602,
        Busy = 1000,       // a second controller, or too many requests waiting
        Forbidden = 1001,  // an observer called a method that changes state
        Version = 1002,    // no protocol version in common
        NotPaused = 1003,  // the method needs the engine to be paused
        BadEntity = 1004,
        Unsupported = 1005, // the null backend, or a feature that is not there
        TooLarge = 1006,
        Timeout = 1007,
        Cancelled = 1008,
        Internal = 1009,
        AssertionFailed = 1010, // an assert.* method found that what it checks does not hold (the data says how)
    };
    [[nodiscard]] const char* errorName(ErrorCode code) noexcept;
    // Every code, for the description of the protocol and for tests.
    [[nodiscard]] const std::vector<ErrorCode>& allErrorCodes();

    // The limits of a connection, announced to the client in `hello`.
    struct Limits {
        size_t maxMessageBytes = 8u * 1024u * 1024u; // one line, in either direction
        size_t maxPending = 16;                      // requests that are waiting or running
        size_t maxBlobBytes = 8u * 1024u * 1024u;    // all the attachments of one result
        size_t maxNesting = 64;                      // how deep a JSON value in a request may go (a deeper one is refused before it is parsed)
    };

    // 64-bit numbers that can be larger than 2^53 (frame counters, hashes) travel as text, so that no client rounds them.
    [[nodiscard]] std::string int64Text(int64_t value);
    [[nodiscard]] std::string uint64Text(uint64_t value);
    [[nodiscard]] bool parseUint64Text(std::string_view text, uint64_t& value) noexcept;

} // Zoom
