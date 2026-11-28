#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include "inspect/protocol/Protocol.hpp"

namespace Lens::Internal::Inspect {

    // The id of a request: a number or a text chosen by the client, echoed in the response. A response to a message that had no usable id has a null id.
    class RequestId {
    public:
        RequestId() = default;
        explicit RequestId(int64_t number) : value_(number) {}
        explicit RequestId(std::string text) : value_(std::move(text)) {}

        [[nodiscard]] bool isNull() const noexcept { return std::holds_alternative<std::monostate>(value_); }
        [[nodiscard]] nlohmann::json toJson() const;
        // A text that is different for different ids (a number 1 and the text "1" are different ids), for sets of ids in flight.
        [[nodiscard]] std::string key() const;
        friend bool operator==(const RequestId& a, const RequestId& b) { return a.value_ == b.value_; }

    private:
        std::variant<std::monostate, int64_t, std::string> value_;
    };

    struct Request {
        RequestId id;
        std::string method;
        nlohmann::json params = nlohmann::json::object(); // always an object
    };

    // What went wrong, for a response: a code, a message that says what to do, and machine-readable details.
    struct Error {
        ErrorCode code{ErrorCode::Internal};
        std::string message;
        nlohmann::json data = nullptr;
    };

    // The result of reading one message: a request, or the error to answer it with (and the id to answer with, null when there was none).
    struct ParsedRequest {
        std::optional<Request> request;
        RequestId replyId;
        Error error;
    };

    // Reads one message (one line of JSON, without its newline). Refuses, with the right code: text that is not JSON (parse_error), a value nested deeper than `limits.maxNesting` (invalid_request),
    // a JSON array, which would be a batch (bad_params: batching is plan.run), anything that is not an object, a missing or empty method, an id that is not a whole number or a text, and params that
    // are not an object (invalid_request or bad_params as JSON-RPC says). Unknown members are ignored.
    [[nodiscard]] ParsedRequest parseRequest(std::string_view line, const Limits& limits);

    // The text of a response, an error response, and an event (a notification: no id), each one line without its newline.
    [[nodiscard]] std::string resultText(const RequestId& id, const nlohmann::json& result, const nlohmann::json& blobs = nullptr);
    [[nodiscard]] std::string errorText(const RequestId& id, const Error& error);
    [[nodiscard]] std::string eventText(uint64_t sequence, const std::string& kind, const nlohmann::json& params);

} // Lens::Internal::Inspect
