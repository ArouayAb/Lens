#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace Lens::Internal::Inspect {

    // The schemas of the methods are a small, strict part of JSON Schema, so that what a client reads in `describe` is what the engine enforces. Supported:
    //   type (one name or a list of: object, array, string, integer, number, boolean, null), properties, required, additionalProperties (true or false),
    //   items (one schema), enum, minimum, maximum, minLength, maxLength, minItems, maxItems, format ("uint64" or "int64": a whole number written as text, see Protocol.hpp),
    //   and the notes title, description, default and examples, which are not checked.
    // Any other keyword is refused when the method is registered, so a schema never says more than the engine checks.
    // A value is checked against a schema before its handler runs: a handler may rely on the shape it asked for.

    struct SchemaIssue {
        std::string path;    // where, for example `params.region.x` (the name given, then the members and indexes)
        std::string message; // what is wrong and what is expected
    };

    // What is wrong with a schema itself (an unknown keyword, a type that does not exist, `required` that is not a list of names...). Empty when it is fine.
    [[nodiscard]] std::vector<SchemaIssue> checkSchema(const nlohmann::json& schema);

    // What is wrong with a value against a schema, at most `limit` issues (the first ones). Empty when it fits. `name` is the first part of every path. The schema must have passed checkSchema (the method table makes sure of it): this function trusts its shape.
    [[nodiscard]] std::vector<SchemaIssue> checkValue(const nlohmann::json& schema, const nlohmann::json& value, const std::string& name = "params", size_t limit = 8);

} // Lens::Internal::Inspect
