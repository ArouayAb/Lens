#include "inspect/methods/MethodTable.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include "inspect/protocol/Schema.hpp"

namespace Lens::Internal::Inspect {

    namespace {

        using Json = nlohmann::json;

        std::vector<std::string> split(const std::string& text, char separator)
        {
            std::vector<std::string> parts;
            size_t start = 0;
            for (;;) {
                const size_t end = text.find(separator, start);
                parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
                if (end == std::string::npos) return parts;
                start = end + 1;
            }
        }

        bool isPart(const std::string& part, bool allowUpper)
        {
            if (part.empty() || !std::islower(static_cast<unsigned char>(part[0]))) return false;
            return std::all_of(part.begin(), part.end(), [&](char c) { return std::isdigit(static_cast<unsigned char>(c)) || std::islower(static_cast<unsigned char>(c)) || (allowUpper && std::isupper(static_cast<unsigned char>(c))); });
        }

        bool validName(const std::string& name)
        {
            const auto parts = split(name, '.');
            return parts.size() >= 2 && std::all_of(parts.begin(), parts.end(), [](const std::string& part) { return isPart(part, true); });
        }

        // A version this engine knows: well formed and not newer than the newest it speaks (the list is newest first).
        bool knownVersion(const std::string& since)
        {
            int major = 0;
            int minor = 0;
            int newestMajor = 0;
            int newestMinor = 0;
            if (!parseVersion(since, major, minor) || !parseVersion(supportedProtocols().front(), newestMajor, newestMinor)) return false;
            return major < newestMajor || (major == newestMajor && minor <= newestMinor);
        }

        void addSchemaProblems(const char* which, const Json& schema, std::vector<std::string>& problems)
        {
            const auto issues = checkSchema(schema);
            for (const SchemaIssue& found : issues) problems.push_back(std::string("the ") + which + " schema: " + found.path + ": " + found.message);
            if (issues.empty() && !(schema.contains("type") && schema["type"] == "object")) problems.push_back(std::string("the ") + which + " schema must have type: object at the top");
        }

        // The link a markdown viewer makes from a heading: `session.step` becomes `sessionstep`.
        std::string anchorOf(const std::string& name)
        {
            std::string anchor;
            for (const char c : name) {
                if (c != '.') anchor += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return anchor;
        }

        std::string codeBlock(const Json& value) { return "```json\n" + value.dump(2) + "\n```\n"; }

    } // namespace

    std::vector<std::string> checkMethod(const Method& method)
    {
        std::vector<std::string> problems;
        const MethodInfo& info = method.info;
        if (!validName(info.name)) problems.push_back("the name must be domain.verb: lowercase first letters, letters and digits, parts joined by dots (for example session.step)");
        if (!knownVersion(info.since)) problems.push_back("since must be a protocol version this engine supports (for example 1.0), not '" + info.since + "'");
        if (info.summary.empty()) problems.push_back("a method needs a summary: one sentence that says what it does");
        if (!method.handler) problems.push_back("a method needs a handler");
        addSchemaProblems("params", info.paramsSchema, problems);
        addSchemaProblems("result", info.resultSchema, problems);
        if (!info.examples.is_array() || info.examples.empty()) {
            problems.push_back("a method needs at least one example ({params, result}): clients and tests learn the shape from it");
        } else {
            for (size_t i = 0; i < info.examples.size(); ++i) {
                const Json& example = info.examples[i];
                const std::string where = "example " + std::to_string(i);
                if (!example.is_object() || !example.contains("params") || !example.contains("result")) {
                    problems.push_back(where + " needs params and result");
                    continue;
                }
                for (const SchemaIssue& found : checkValue(info.paramsSchema, example["params"], where + " params")) problems.push_back(found.path + ": " + found.message);
                for (const SchemaIssue& found : checkValue(info.resultSchema, example["result"], where + " result")) problems.push_back(found.path + ": " + found.message);
            }
        }
        return problems;
    }

    void MethodTable::add(Method method)
    {
        if (frozen_.load()) throw std::invalid_argument("the method table is frozen (connections may be served): register methods before that");
        std::vector<std::string> problems = checkMethod(method);
        if (methods_.count(method.info.name) != 0) problems.push_back("the name is already taken");
        if (!problems.empty()) {
            std::string message = "the method '" + method.info.name + "' cannot be registered:";
            for (const std::string& problem : problems) message += "\n  - " + problem;
            throw std::invalid_argument(message);
        }
        const std::string name = method.info.name;
        methods_.emplace(name, std::move(method));
    }

    void MethodTable::addCore(Method method)
    {
        if (method.info.name.rfind("ext.", 0) == 0) throw std::invalid_argument("the method '" + method.info.name + "' cannot be registered: names that start with ext. are a game's, use addExtension");
        add(std::move(method));
    }

    void MethodTable::addExtension(const std::string& game, Method method)
    {
        if (!isPart(game, false)) throw std::invalid_argument("the game id '" + game + "' must be lowercase letters and digits, starting with a letter (for example bench)");
        const std::string prefix = "ext." + game + ".";
        if (method.info.name.rfind(prefix, 0) != 0 || method.info.name.size() == prefix.size()) {
            throw std::invalid_argument("the method '" + method.info.name + "' cannot be registered: a method of the game " + game + " is named " + prefix + "<verb>");
        }
        add(std::move(method));
    }

    const Method* MethodTable::find(std::string_view name) const
    {
        const auto found = methods_.find(name);
        return found == methods_.end() ? nullptr : &found->second;
    }

    std::vector<const Method*> MethodTable::list() const
    {
        std::vector<const Method*> all;
        all.reserve(methods_.size());
        for (const auto& [name, method] : methods_) all.push_back(&method);
        return all;
    }

    std::vector<std::string> checkExamples(const MethodSource& source, const std::function<bool(const Method&)>& skip)
    {
        std::vector<std::string> failures;
        for (const Method* method : source.list()) {
            if (skip && skip(*method)) continue;
            for (size_t i = 0; i < method->info.examples.size(); ++i) {
                const std::string where = method->info.name + " example " + std::to_string(i);
                Request request;
                request.id = RequestId(1);
                request.method = method->info.name;
                request.params = method->info.examples[i]["params"];
                CallContext context;
                context.role = Role::Controller;
                try {
                    const HandlerResult result = method->handler(request, context);
                    for (const SchemaIssue& found : checkValue(method->info.resultSchema, result.result, "result")) failures.push_back(where + ": " + found.path + ": " + found.message);
                } catch (const MethodError& error) {
                    failures.push_back(where + ": the handler refused its own example: " + error.error().message);
                } catch (const std::exception& error) {
                    failures.push_back(where + ": the handler threw: " + error.what());
                } catch (...) {
                    failures.push_back(where + ": the handler threw something that is not an exception");
                }
            }
        }
        return failures;
    }

    std::string referenceMarkdown(const MethodSource& source)
    {
        std::string text = "# Inspection protocol: methods\n\nGenerated from the method table. Do not edit by hand.\n\n";
        const auto methods = source.list();
        for (const Method* method : methods) text += "- [`" + method->info.name + "`](#" + anchorOf(method->info.name) + ") " + method->info.summary + "\n";
        for (const Method* method : methods) {
            const MethodInfo& info = method->info;
            text += "\n## `" + info.name + "`\n\n" + info.summary + "\n\n";
            text += "Since " + info.since + ". Role: " + roleName(info.role) + "." + (info.deprecated ? " **Deprecated.**" : "") + "\n\n";
            text += "**Params**\n\n" + codeBlock(info.paramsSchema) + "\n**Result**\n\n" + codeBlock(info.resultSchema);
            if (!info.errors.empty()) {
                text += "\n**Errors** (besides the general ones): ";
                for (size_t i = 0; i < info.errors.size(); ++i) text += std::string(i == 0 ? "" : ", ") + "`" + errorName(info.errors[i]) + "`";
                text += "\n";
            }
            for (const Json& example : info.examples) text += "\n**Example**\n\n" + codeBlock(example);
        }
        return text;
    }

} // Lens::Internal::Inspect
