#pragma once

#include <atomic>
#include <exception>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>
#include "inspect/Framing.hpp"
#include "inspect/Message.hpp"
#include "inspect/Protocol.hpp"

namespace Lens::Internal::Inspect {

    // What a client is told about a method (`describe`): the role it needs is part of it, so the server checks roles in one place and not in every handler.
    struct MethodInfo {
        std::string name;                 // `domain.verb`, or `ext.<game>.<verb>`
        std::string since;                // the protocol version it appeared in
        bool deprecated{false};
        Role role{Role::Observer};        // the least role that may call it
        nlohmann::json paramsSchema = nlohmann::json::object();
        nlohmann::json resultSchema = nlohmann::json::object();
        std::vector<ErrorCode> errors;    // the codes it may answer with, besides the general ones
        nlohmann::json examples = nlohmann::json::array(); // [{params, result}]
    };

    // What a handler is given: the role of the caller, and a flag that becomes true when the client cancels the request (a long handler looks at it now and then).
    struct CallContext {
        Role role{Role::Observer};
        uint64_t connection{0};
        const std::atomic<bool>* cancelled{nullptr};
        [[nodiscard]] bool isCancelled() const noexcept { return cancelled != nullptr && cancelled->load(); }
    };

    // What a handler returns: the result, and attachments that travel beside it.
    struct HandlerResult {
        nlohmann::json result = nlohmann::json::object();
        std::vector<Blob> blobs;
    };

    // A handler says it cannot do what was asked by throwing this; any other exception is answered as `internal`.
    class MethodError : public std::exception {
    public:
        MethodError(ErrorCode code, std::string message, nlohmann::json data = nullptr) : error_{code, std::move(message), std::move(data)} {}
        [[nodiscard]] const Error& error() const noexcept { return error_; }
        [[nodiscard]] const char* what() const noexcept override { return error_.message.c_str(); }

    private:
        Error error_;
    };

    using Handler = std::function<HandlerResult(const Request&, CallContext&)>;

    struct Method {
        MethodInfo info;
        Handler handler;
    };

    // Where methods are found. The real table, with its registration rules, the generated reference and the extension namespace, is ticket #171; this is only what the core needs of it.
    class MethodSource {
    public:
        virtual ~MethodSource() = default;
        [[nodiscard]] virtual const Method* find(std::string_view name) const = 0;
        // Every method, in the order of their names.
        [[nodiscard]] virtual std::vector<const Method*> list() const = 0;
    };

    // A small table made of what is added to it: enough for the core and its tests. A name added twice is an error.
    class SimpleMethodTable final : public MethodSource {
    public:
        // Throws std::invalid_argument for an empty name or a name that is already there.
        void add(Method method);
        [[nodiscard]] const Method* find(std::string_view name) const override;
        [[nodiscard]] std::vector<const Method*> list() const override;

    private:
        std::map<std::string, Method, std::less<>> methods_;
    };

    // The description of a method as a client reads it.
    [[nodiscard]] nlohmann::json describeMethod(const MethodInfo& info);

} // Lens::Internal::Inspect
