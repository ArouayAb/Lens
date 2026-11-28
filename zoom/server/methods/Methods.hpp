#pragma once

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>
#include "zoom/server/protocol/Framing.hpp"
#include "zoom/server/protocol/Message.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    // What a client is told about a method (`describe`): the role it needs is part of it, so the server checks roles in one place and not in every handler.
    struct MethodInfo {
        std::string name;                 // `domain.verb`, or `ext.<game>.<verb>`
        std::string since;                // the protocol version it appeared in
        std::string summary;              // one sentence that says what it does: it becomes the description of the tool an adapter makes from it
        bool deprecated{false};
        Role role{Role::Observer};        // the least role that may call it
        nlohmann::json paramsSchema = nlohmann::json::object();
        nlohmann::json resultSchema = nlohmann::json::object();
        std::vector<ErrorCode> errors;    // the codes it may answer with, besides the general ones
        nlohmann::json examples = nlohmann::json::array(); // [{params, result}]
    };

    // What a handler is given: the role of the caller, and a flag that becomes true when the client cancels the request (a long handler looks at it now and then; work that goes on after the call keeps its own share of it).
    struct CallContext {
        Role role{Role::Observer};
        uint64_t connection{0};
        // Shared, so that work that outlives the call (a step) may keep it: the connection may end while the work goes on, and the flag must not.
        std::shared_ptr<const std::atomic<bool>> cancelled;
        [[nodiscard]] bool isCancelled() const noexcept { return cancelled != nullptr && cancelled->load(); }
    };

    // What a handler returns: the result, and attachments that travel beside it.
    struct HandlerResult {
        nlohmann::json result = nlohmann::json::object();
        std::vector<Blob> blobs;
        // A handler whose work takes many frames (a step) cannot answer in this call. It sets `deferred` and the connection answers nothing and runs no other request until whoever holds the work
        // calls Connection::finishDeferred or failDeferred, on the engine's thread. `result` and `blobs` are ignored. The CallContext's cancel flag stays valid for whoever holds a share of it, even if the connection ends.
        bool deferred{false};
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

    // Where methods are found. The one implementation is MethodTable (MethodTable.hpp); the core only needs this much of it.
    class MethodSource {
    public:
        virtual ~MethodSource() = default;
        [[nodiscard]] virtual const Method* find(std::string_view name) const = 0;
        // Every method, in the order of their names.
        [[nodiscard]] virtual std::vector<const Method*> list() const = 0;
    };

    // A method made in one call: every field a registration needs, in the order they are written down. The groups of methods (session, capture, ...) use it instead of each filling the struct by hand.
    [[nodiscard]] Method makeMethod(const char* name, const char* summary, Role role, nlohmann::json params, nlohmann::json result, nlohmann::json examples, std::vector<ErrorCode> errors, Handler handler);

    // The description of a method as a client reads it.
    [[nodiscard]] nlohmann::json describeMethod(const MethodInfo& info);

} // Zoom
