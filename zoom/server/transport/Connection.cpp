#include "zoom/server/transport/Connection.hpp"

#include <algorithm>
#include "zoom/server/protocol/Schema.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // The highest version of ours that the client also lists, or an empty text.
        std::string chooseProtocol(const Json& listed)
        {
            std::string best;
            int bestMajor = -1;
            int bestMinor = -1;
            for (const std::string& ours : supportedProtocols()) {
                for (const Json& item : listed) {
                    if (!item.is_string() || item.get<std::string>() != ours) continue;
                    int major = 0;
                    int minor = 0;
                    if (!parseVersion(ours, major, minor)) continue;
                    if (major > bestMajor || (major == bestMajor && minor > bestMinor)) {
                        best = ours;
                        bestMajor = major;
                        bestMinor = minor;
                    }
                }
            }
            return best;
        }

        // What hello tells about each method: enough to choose from before describing it.
        Json methodList(const MethodSource& methods)
        {
            Json list = Json::array();
            for (const Method* method : methods.list()) {
                Json entry = {{"name", method->info.name}, {"since", method->info.since}, {"summary", method->info.summary}, {"role", roleName(method->info.role)}};
                if (method->info.deprecated) entry["deprecated"] = true;
                list.push_back(entry);
            }
            return list;
        }

    } // namespace

    Connection::Connection(uint64_t id, const ConnectionConfig& config, const MethodSource& methods, RoleArbiter& arbiter, std::unique_ptr<Framing> framing, std::unique_ptr<BlobEncoder> blobs) :
        id_(id), config_(config), methods_(methods), arbiter_(arbiter), framing_(std::move(framing)), blobs_(std::move(blobs))
    {
    }

    Connection::~Connection()
    {
        if (config_.warnings != nullptr) config_.warnings->forget(id_);
        arbiter_.release(id_);
    }

    bool Connection::greeted() const
    {
        std::lock_guard lock(mutex_);
        return greeted_;
    }

    Role Connection::role() const
    {
        std::lock_guard lock(mutex_);
        return role_;
    }

    size_t Connection::pendingCount() const
    {
        std::lock_guard lock(mutex_);
        return inFlight_.size();
    }

    std::string Connection::answer(const RequestId& id, const Json& result, const std::vector<Blob>& blobs) const
    {
        size_t total = 0;
        for (const Blob& blob : blobs) total += blob.bytes.size();
        if (total > config_.limits.maxBlobBytes) {
            return refuse(id, ErrorCode::TooLarge, "the attachments are " + std::to_string(total) + " bytes, over the limit of " + std::to_string(config_.limits.maxBlobBytes) + ": ask for less (crop or scale)",
                          {{"limit", config_.limits.maxBlobBytes}, {"size", total}});
        }
        Json described = Json::array();
        for (size_t i = 0; i < blobs.size(); ++i) described.push_back(blobs_->describe(blobs[i], i));
        const Json warnings = config_.warnings != nullptr && result.is_object() ? config_.warnings->take(id_) : Json::array();
        const bool carryWarnings = !warnings.empty();
        Json withWarnings; // a copy of the result only when there is something to add to it: the answers can be big
        if (carryWarnings) {
            withWarnings = result;
            withWarnings["warnings"] = warnings;
        }
        std::string text = resultText(id, carryWarnings ? withWarnings : result, described);
        if (text.size() > config_.limits.maxMessageBytes) {
            return refuse(id, ErrorCode::TooLarge, "the response is " + std::to_string(text.size()) + " bytes, over the limit of " + std::to_string(config_.limits.maxMessageBytes) + ": ask for less (crop, scale or a shorter range)",
                          {{"limit", config_.limits.maxMessageBytes}, {"size", text.size()}});
        }
        return framing_->frame(text);
    }

    std::string Connection::refuse(const RequestId& id, ErrorCode code, std::string message, Json data) const
    {
        return framing_->frame(errorText(id, {code, std::move(message), std::move(data)}));
    }

    std::string Connection::refuse(const RequestId& id, const Error& error) const
    {
        return framing_->frame(errorText(id, error));
    }

    std::string Connection::event(uint64_t sequence, const std::string& kind, const Json& params) const
    {
        if (!greeted()) return {};
        return framing_->frame(eventText(sequence, kind, params));
    }

    // --- The I/O side -----------------------------------------------------------------------------------------------

    std::vector<std::string> Connection::receive(std::span<const uint8_t> bytes)
    {
        std::vector<std::string> out;
        Framing::Chunk chunk;
        {
            std::lock_guard lock(mutex_); // the framing keeps the part of a line that has not ended: one reader at a time
            chunk = framing_->feed(bytes);
        }
        for (size_t i = 0; i < chunk.oversized; ++i) {
            out.push_back(refuse({}, ErrorCode::TooLarge, "a message was longer than " + std::to_string(config_.limits.maxMessageBytes) + " bytes and was skipped: send less", {{"limit", config_.limits.maxMessageBytes}}));
        }
        for (const std::string& line : chunk.messages) {
            ParsedRequest parsed = parseRequest(line, config_.limits);
            if (!parsed.request) {
                out.push_back(refuse(parsed.replyId, parsed.error));
                continue;
            }
            handle(*parsed.request, out);
        }
        return out;
    }

    void Connection::handle(const Request& request, std::vector<std::string>& out)
    {
        if (request.method == "hello") {
            hello(request, out);
            return;
        }
        if (!greeted()) {
            out.push_back(refuse(request.id, ErrorCode::BadParams, "say hello first: the first message of a connection is hello"));
            return;
        }
        if (request.method == "describe") {
            describe(request, out);
            return;
        }
        if (request.method == "cancel") {
            cancel(request, out);
            return;
        }
        const Method* method = methods_.find(request.method);
        if (method == nullptr) {
            out.push_back(refuse(request.id, ErrorCode::MethodNotFound, "there is no method " + request.method + ": see the list in the answer to hello, or describe", {{"method", request.method}}));
            return;
        }
        {
            std::lock_guard lock(mutex_);
            if (method->info.role == Role::Controller && role_ != Role::Controller) {
                out.push_back(refuse(request.id, ErrorCode::Forbidden, request.method + " changes the state of the engine, which only the controller may do: this connection is an observer", {{"method", request.method}, {"role", roleName(role_)}}));
                return;
            }
        }
        // The params must fit the schema the client was told in describe: a handler may rely on its shape. (Outside the lock: a big message is walked once, and answering others is not held up.)
        if (const auto issues = checkValue(method->info.paramsSchema, request.params); !issues.empty()) {
            Json list = Json::array();
            for (const SchemaIssue& found : issues) list.push_back({{"path", found.path}, {"message", found.message}});
            out.push_back(refuse(request.id, ErrorCode::BadParams, "the params of " + request.method + " do not fit: " + issues.front().path + " " + issues.front().message + " (describe " + request.method + " shows the schema)", {{"issues", list}}));
            return;
        }
        std::lock_guard lock(mutex_);
        if (inFlight_.count(request.id.key()) != 0) {
            out.push_back(refuse(request.id, ErrorCode::BadParams, "a request with this id is still waiting or running: use another id"));
            return;
        }
        if (inFlight_.size() >= config_.limits.maxPending) {
            out.push_back(refuse(request.id, ErrorCode::Busy, "too many requests are waiting (" + std::to_string(config_.limits.maxPending) + "): wait for answers before sending more", {{"limit", config_.limits.maxPending}}));
            return;
        }
        auto cancelled = std::make_shared<std::atomic<bool>>(false);
        inFlight_.emplace(request.id.key(), cancelled);
        queue_.push_back({request, method, cancelled});
    }

    void Connection::hello(const Request& request, std::vector<std::string>& out)
    {
        {
            std::lock_guard lock(mutex_);
            if (greeted_) {
                out.push_back(refuse(request.id, ErrorCode::BadParams, "hello was already said on this connection"));
                return;
            }
        }
        const Json& params = request.params;
        const auto protocols = params.find("protocols");
        if (protocols == params.end() || !protocols->is_array() || protocols->empty()) {
            out.push_back(refuse(request.id, ErrorCode::BadParams, "hello needs protocols: a list of the protocol versions the client speaks, for example [\"1.0\"]", {{"path", "protocols"}}));
            return;
        }
        Role wanted = Role::Observer;
        if (const auto role = params.find("role"); role != params.end()) {
            if (!role->is_string() || !roleFromName(role->get<std::string>(), wanted)) {
                out.push_back(refuse(request.id, ErrorCode::BadParams, "role is \"controller\" or \"observer\"", {{"path", "role"}}));
                return;
            }
        }
        bool orObserver = false;
        if (const auto accept = params.find("orObserver"); accept != params.end()) {
            if (!accept->is_boolean()) {
                out.push_back(refuse(request.id, ErrorCode::BadParams, "orObserver is true or false", {{"path", "orObserver"}}));
                return;
            }
            orObserver = accept->get<bool>();
        }
        const std::string protocol = chooseProtocol(*protocols);
        if (protocol.empty()) {
            out.push_back(refuse(request.id, ErrorCode::Version, "no protocol version in common: this engine speaks the versions in data.supported", {{"supported", supportedProtocols()}}));
            return;
        }
        const RoleArbiter::Grant grant = arbiter_.request(id_, wanted, orObserver);
        if (!grant.granted) {
            out.push_back(refuse(request.id, ErrorCode::Busy, "another client is the controller: connect as an observer, or say orObserver to be made one", {{"role", "observer"}}));
            return;
        }
        {
            std::lock_guard lock(mutex_);
            greeted_ = true;
            role_ = grant.role;
        }
        const Json result = {{"protocol", protocol},
                             {"connection", uint64Text(id_)},
                             {"engine", {{"version", config_.engine.version}, {"backend", config_.engine.backend}, {"gpu", config_.engine.gpu}, {"build", config_.engine.build}}},
                             {"role", roleName(grant.role)},
                             {"capabilities", {{"blobs", Json::array({blobs_->name()})}, {"modes", config_.engine.modes}}},
                             {"methods", methodList(methods_)},
                             {"limits", {{"maxMessageBytes", config_.limits.maxMessageBytes}, {"maxPending", config_.limits.maxPending}, {"maxBlobBytes", config_.limits.maxBlobBytes}}}};
        out.push_back(answer(request.id, result));
    }

    void Connection::describe(const Request& request, std::vector<std::string>& out)
    {
        const auto name = request.params.find("method");
        if (name == request.params.end() || !name->is_string()) {
            out.push_back(refuse(request.id, ErrorCode::BadParams, "describe needs method: the name of a method from the list in hello", {{"path", "method"}}));
            return;
        }
        const Method* method = methods_.find(name->get<std::string>());
        if (method == nullptr) {
            out.push_back(refuse(request.id, ErrorCode::MethodNotFound, "there is no method " + name->get<std::string>(), {{"method", name->get<std::string>()}}));
            return;
        }
        out.push_back(answer(request.id, describeMethod(method->info)));
    }

    void Connection::cancel(const Request& request, std::vector<std::string>& out)
    {
        const auto target = request.params.find("id");
        if (target == request.params.end()) {
            out.push_back(refuse(request.id, ErrorCode::BadParams, "cancel needs id: the id of the request to cancel", {{"path", "id"}}));
            return;
        }
        RequestId which;
        if (target->is_number_integer()) which = RequestId(target->get<int64_t>());
        else if (target->is_string()) which = RequestId(target->get<std::string>());
        else {
            out.push_back(refuse(request.id, ErrorCode::BadParams, "the id to cancel is a whole number or a text", {{"path", "id"}}));
            return;
        }
        bool found = false;
        {
            std::lock_guard lock(mutex_);
            if (const auto flight = inFlight_.find(which.key()); flight != inFlight_.end()) {
                flight->second->store(true);
                found = true;
            }
        }
        out.push_back(answer(request.id, {{"cancelled", found}}));
    }

    // --- The engine side --------------------------------------------------------------------------------------------

    bool Connection::hasDeferred() const
    {
        std::lock_guard lock(mutex_);
        return deferred_.has_value();
    }

    std::optional<Connection::Job> Connection::takeDeferred()
    {
        std::lock_guard lock(mutex_);
        std::optional<Job> job = std::move(deferred_);
        deferred_.reset();
        if (job) inFlight_.erase(job->request.id.key());
        return job;
    }

    std::string Connection::finishDeferred(const HandlerResult& result)
    {
        const std::optional<Job> job = takeDeferred();
        return job ? answer(job->request.id, result.result, result.blobs) : std::string();
    }

    std::string Connection::failDeferred(const Error& error)
    {
        const std::optional<Job> job = takeDeferred();
        return job ? refuse(job->request.id, error) : std::string();
    }

    std::vector<std::string> Connection::runPending()
    {
        std::vector<std::string> out;
        for (;;) {
            Job job;
            {
                std::lock_guard lock(mutex_);
                if (deferred_.has_value() || queue_.empty()) break; // a request that is being answered later holds back the others
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            std::string response;
            if (job.cancelled->load()) {
                response = refuse(job.request.id, ErrorCode::Cancelled, "the request was cancelled before it ran");
            } else {
                CallContext context;
                context.role = role();
                context.connection = id_;
                context.cancelled = job.cancelled;
                try {
                    HandlerResult result = job.method->handler(job.request, context);
                    if (result.deferred) {
                        std::lock_guard lock(mutex_);
                        deferred_ = std::move(job);
                        break;
                    }
                    response = answer(job.request.id, result.result, result.blobs);
                } catch (const MethodError& error) {
                    response = refuse(job.request.id, error.error());
                } catch (const std::exception& error) {
                    response = refuse(job.request.id, ErrorCode::Internal, std::string("the method failed: ") + error.what());
                } catch (...) {
                    response = refuse(job.request.id, ErrorCode::Internal, "the method failed");
                }
            }
            {
                std::lock_guard lock(mutex_);
                inFlight_.erase(job.request.id.key());
            }
            out.push_back(std::move(response));
        }
        return out;
    }

} // Zoom
