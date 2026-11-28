#include "inspect/protocol/Schema.hpp"

#include <algorithm>
#include <charconv>
#include <set>
#include "inspect/protocol/Protocol.hpp"

namespace Lens::Internal::Inspect {

    namespace {

        using Json = nlohmann::json;

        const std::set<std::string, std::less<>>& keywords()
        {
            static const std::set<std::string, std::less<>> all = {"type",      "properties", "required",  "additionalProperties", "items",    "enum",    "minimum", "maximum",
                                                                   "minLength", "maxLength",  "minItems",  "maxItems",             "format",   "title",   "description", "default", "examples"};
            return all;
        }

        const std::set<std::string, std::less<>>& typeNames()
        {
            static const std::set<std::string, std::less<>> all = {"object", "array", "string", "integer", "number", "boolean", "null"};
            return all;
        }

        std::string child(const std::string& path, const std::string& member) { return path + "." + member; }

        void issue(std::vector<SchemaIssue>& out, std::string path, std::string message) { out.push_back({std::move(path), std::move(message)}); }

        void schemaIssues(const Json& schema, const std::string& path, std::vector<SchemaIssue>& out)
        {
            if (!schema.is_object()) {
                issue(out, path, "a schema is a JSON object");
                return;
            }
            for (const auto& [key, value] : schema.items()) {
                if (keywords().count(key) == 0) issue(out, child(path, key), "the keyword " + key + " is not supported: use only the keywords listed in Schema.hpp");
            }
            if (const auto type = schema.find("type"); type != schema.end()) {
                const auto badType = [&](const Json& name) { return !name.is_string() || typeNames().count(name.get<std::string>()) == 0; };
                if (type->is_array()) {
                    if (type->empty()) issue(out, child(path, "type"), "type lists at least one type name");
                    for (const Json& name : *type) if (badType(name)) issue(out, child(path, "type"), "type names are object, array, string, integer, number, boolean and null");
                } else if (badType(*type)) {
                    issue(out, child(path, "type"), "type is one of object, array, string, integer, number, boolean and null (or a list of them)");
                }
            }
            if (const auto properties = schema.find("properties"); properties != schema.end()) {
                if (!properties->is_object()) issue(out, child(path, "properties"), "properties is an object of schemas, one for each member");
                else for (const auto& [name, sub] : properties->items()) schemaIssues(sub, child(child(path, "properties"), name), out);
            }
            if (const auto required = schema.find("required"); required != schema.end()) {
                const bool names = required->is_array() && std::all_of(required->begin(), required->end(), [](const Json& n) { return n.is_string(); });
                if (!names) issue(out, child(path, "required"), "required is a list of member names");
                else if (const auto properties = schema.find("properties"); properties != schema.end() && properties->is_object()) {
                    for (const Json& name : *required) {
                        if (!properties->contains(name.get<std::string>())) issue(out, child(path, "required"), "required names " + name.get<std::string>() + ", which has no schema in properties");
                    }
                }
            }
            if (const auto extra = schema.find("additionalProperties"); extra != schema.end() && !extra->is_boolean()) issue(out, child(path, "additionalProperties"), "additionalProperties is true or false");
            if (const auto items = schema.find("items"); items != schema.end()) schemaIssues(*items, child(path, "items"), out);
            if (const auto values = schema.find("enum"); values != schema.end() && (!values->is_array() || values->empty())) issue(out, child(path, "enum"), "enum is a list of the allowed values");
            for (const char* number : {"minimum", "maximum"}) {
                if (const auto found = schema.find(number); found != schema.end() && !found->is_number()) issue(out, child(path, number), std::string(number) + " is a number");
            }
            for (const char* count : {"minLength", "maxLength", "minItems", "maxItems"}) {
                if (const auto found = schema.find(count); found != schema.end() && !(found->is_number_integer() && found->get<int64_t>() >= 0)) issue(out, child(path, count), std::string(count) + " is a whole number, zero or more");
            }
            if (const auto format = schema.find("format"); format != schema.end() && (!format->is_string() || (*format != "uint64" && *format != "int64"))) {
                issue(out, child(path, "format"), "format is uint64 or int64");
            }
        }

        bool hasType(const Json& value, const std::string& type)
        {
            if (type == "object") return value.is_object();
            if (type == "array") return value.is_array();
            if (type == "string") return value.is_string();
            if (type == "integer") return value.is_number_integer();
            if (type == "number") return value.is_number();
            if (type == "boolean") return value.is_boolean();
            return value.is_null();
        }

        std::string describeType(const Json& value)
        {
            if (value.is_number_integer()) return "a whole number";
            if (value.is_number()) return "a decimal number";
            if (value.is_string()) return "a text";
            if (value.is_boolean()) return "true or false";
            if (value.is_array()) return "a list";
            if (value.is_object()) return "an object";
            return "null";
        }

        std::string typeList(const Json& type)
        {
            if (type.is_string()) return type.get<std::string>();
            std::string text;
            for (const Json& name : type) text += (text.empty() ? "" : " or ") + name.get<std::string>();
            return text;
        }

        void valueIssues(const Json& schema, const Json& value, const std::string& path, size_t limit, std::vector<SchemaIssue>& out)
        {
            if (out.size() >= limit) return;
            if (const auto type = schema.find("type"); type != schema.end()) {
                bool fits = false;
                if (type->is_array()) fits = std::any_of(type->begin(), type->end(), [&](const Json& name) { return hasType(value, name.get<std::string>()); });
                else fits = hasType(value, type->get<std::string>());
                if (!fits) {
                    issue(out, path, "expected " + typeList(*type) + ", found " + describeType(value));
                    return; // the other rules assume the type
                }
            }
            if (const auto values = schema.find("enum"); values != schema.end() && std::find(values->begin(), values->end(), value) == values->end()) {
                std::string allowed;
                for (const Json& one : *values) allowed += (allowed.empty() ? "" : ", ") + one.dump();
                issue(out, path, "expected one of " + allowed + ", found " + value.dump().substr(0, 60));
            }
            if (value.is_number()) {
                if (const auto minimum = schema.find("minimum"); minimum != schema.end() && value.get<double>() < minimum->get<double>()) issue(out, path, "must be at least " + minimum->dump());
                if (const auto maximum = schema.find("maximum"); maximum != schema.end() && value.get<double>() > maximum->get<double>()) issue(out, path, "must be at most " + maximum->dump());
            }
            if (value.is_string()) {
                const std::string& text = value.get_ref<const std::string&>();
                if (const auto min = schema.find("minLength"); min != schema.end() && text.size() < min->get<size_t>()) issue(out, path, "must have at least " + min->dump() + " characters");
                if (const auto max = schema.find("maxLength"); max != schema.end() && text.size() > max->get<size_t>()) issue(out, path, "must have at most " + max->dump() + " characters");
                if (const auto format = schema.find("format"); format != schema.end()) {
                    bool good = false;
                    if (*format == "uint64") {
                        uint64_t parsed = 0;
                        good = parseUint64Text(text, parsed);
                    } else {
                        int64_t parsed = 0;
                        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
                        good = error == std::errc() && end == text.data() + text.size();
                    }
                    if (!good) issue(out, path, "must be a whole number written as text (64-bit numbers are text, so no digit is lost)");
                }
            }
            if (value.is_array()) {
                if (const auto min = schema.find("minItems"); min != schema.end() && value.size() < min->get<size_t>()) issue(out, path, "must have at least " + min->dump() + " items");
                if (const auto max = schema.find("maxItems"); max != schema.end() && value.size() > max->get<size_t>()) issue(out, path, "must have at most " + max->dump() + " items");
                if (const auto items = schema.find("items"); items != schema.end()) {
                    for (size_t i = 0; i < value.size() && out.size() < limit; ++i) valueIssues(*items, value[i], path + "[" + std::to_string(i) + "]", limit, out);
                }
            }
            if (value.is_object()) {
                if (const auto required = schema.find("required"); required != schema.end()) {
                    for (const Json& name : *required) {
                        if (!value.contains(name.get<std::string>())) issue(out, child(path, name.get<std::string>()), "is required");
                    }
                }
                const auto properties = schema.find("properties");
                const auto extra = schema.find("additionalProperties");
                for (const auto& [name, member] : value.items()) {
                    if (out.size() >= limit) return;
                    if (properties != schema.end() && properties->contains(name)) valueIssues((*properties)[name], member, child(path, name), limit, out);
                    else if (extra != schema.end() && *extra == false) issue(out, child(path, name), "is not a known member");
                }
            }
        }

    } // namespace

    std::vector<SchemaIssue> checkSchema(const Json& schema)
    {
        std::vector<SchemaIssue> out;
        schemaIssues(schema, "schema", out);
        return out;
    }

    std::vector<SchemaIssue> checkValue(const Json& schema, const Json& value, const std::string& name, size_t limit)
    {
        std::vector<SchemaIssue> out;
        valueIssues(schema, value, name, limit, out);
        return out;
    }

} // Lens::Internal::Inspect
