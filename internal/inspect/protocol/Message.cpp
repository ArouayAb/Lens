#include "inspect/protocol/Message.hpp"

#include <algorithm>

namespace Lens::Internal::Inspect {

    namespace {

        using Json = nlohmann::json;

        // How deep the brackets of a text go, outside of strings, counted without parsing it: a value nested a million deep is refused before it can use the stack.
        size_t nestingDepth(std::string_view text)
        {
            size_t depth = 0;
            size_t deepest = 0;
            bool inString = false;
            bool escaped = false;
            for (const char c : text) {
                if (inString) {
                    if (escaped) escaped = false;
                    else if (c == '\\') escaped = true;
                    else if (c == '"') inString = false;
                    continue;
                }
                if (c == '"') inString = true;
                else if (c == '[' || c == '{') deepest = std::max(deepest, ++depth);
                else if ((c == ']' || c == '}') && depth > 0) --depth;
            }
            return deepest;
        }

        ParsedRequest refuse(ErrorCode code, std::string message, RequestId id = {})
        {
            ParsedRequest parsed;
            parsed.replyId = std::move(id);
            parsed.error = {code, std::move(message), nullptr};
            return parsed;
        }

    } // namespace

    Json RequestId::toJson() const
    {
        if (const auto* number = std::get_if<int64_t>(&value_)) return *number;
        if (const auto* text = std::get_if<std::string>(&value_)) return *text;
        return nullptr;
    }

    std::string RequestId::key() const
    {
        if (const auto* number = std::get_if<int64_t>(&value_)) return "n" + std::to_string(*number);
        if (const auto* text = std::get_if<std::string>(&value_)) return "s" + *text;
        return "null";
    }

    ParsedRequest parseRequest(std::string_view line, const Limits& limits)
    {
        if (nestingDepth(line) > limits.maxNesting) return refuse(ErrorCode::InvalidRequest, "the message is nested deeper than " + std::to_string(limits.maxNesting) + " levels: send a flatter one");
        const Json value = Json::parse(line.begin(), line.end(), nullptr, false);
        if (value.is_discarded()) return refuse(ErrorCode::ParseError, "the line is not valid JSON: send one JSON object per line");
        if (value.is_array()) return refuse(ErrorCode::BadParams, "batches are not supported: send one request per line (or use plan.run to run several steps)");
        if (!value.is_object()) return refuse(ErrorCode::InvalidRequest, "a request is a JSON object with a method and an id");

        // The id first, so that every later refusal can say which request it answers.
        RequestId id;
        if (const auto found = value.find("id"); found != value.end()) {
            if (found->is_number_integer()) id = RequestId(found->get<int64_t>());
            else if (found->is_string()) id = RequestId(found->get<std::string>());
            else return refuse(ErrorCode::InvalidRequest, "the id of a request is a whole number or a text");
        } else {
            return refuse(ErrorCode::InvalidRequest, "a request needs an id (a whole number or a text), which the response repeats");
        }

        const auto method = value.find("method");
        if (method == value.end() || !method->is_string() || method->get<std::string>().empty()) return refuse(ErrorCode::InvalidRequest, "a request needs a method name", id);

        Request request;
        request.id = id;
        request.method = method->get<std::string>();
        if (const auto params = value.find("params"); params != value.end() && !params->is_null()) {
            if (!params->is_object()) return refuse(ErrorCode::BadParams, "params must be a JSON object", id);
            request.params = *params;
        }
        ParsedRequest parsed;
        parsed.replyId = id;
        parsed.request = std::move(request);
        return parsed;
    }

    std::string resultText(const RequestId& id, const Json& result, const Json& blobs)
    {
        Json response = {{"jsonrpc", "2.0"}, {"id", id.toJson()}, {"result", result}};
        if (blobs.is_array() && !blobs.empty()) response["blobs"] = blobs;
        return response.dump(-1, ' ', false, Json::error_handler_t::replace);
    }

    std::string errorText(const RequestId& id, const Error& error)
    {
        Json body = {{"code", static_cast<int>(error.code)}, {"name", errorName(error.code)}, {"message", error.message}};
        if (!error.data.is_null()) body["data"] = error.data;
        const Json response = {{"jsonrpc", "2.0"}, {"id", id.toJson()}, {"error", body}};
        return response.dump(-1, ' ', false, Json::error_handler_t::replace);
    }

    std::string eventText(uint64_t sequence, const std::string& kind, const Json& params)
    {
        Json body = params.is_object() ? params : Json::object();
        body["seq"] = uint64Text(sequence);
        body["kind"] = kind;
        const Json message = {{"jsonrpc", "2.0"}, {"method", "event"}, {"params", body}};
        return message.dump(-1, ' ', false, Json::error_handler_t::replace);
    }

} // Lens::Internal::Inspect
