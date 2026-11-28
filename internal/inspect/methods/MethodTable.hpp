#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "inspect/methods/Methods.hpp"

namespace Lens::Internal::Inspect {

    // The one table of methods. Every method is registered here once, with everything that is said about it, and everything else is made from the table: what `hello` lists, what `describe` answers,
    // the reference document (referenceMarkdown), the contract test (checkExamples), and the tools of the adapter. They cannot disagree because there is nothing else to write.
    //
    // A method is refused when it is registered, with every problem in one message, if:
    //   its name is not `domain.verb` (lowercase first letter, letters and digits, at least two parts); its `since` is not a protocol version this engine knows; it has no summary or no handler;
    //   its params or result schema is not a valid schema (see Schema.hpp) with `type: object` at the top; it has no example; or an example does not fit its schemas.
    // A name that is already taken is refused too.
    //
    // Two ways in, so that a name tells who owns the method:
    //   addCore: the engine's own methods (any `domain.verb` except `ext.`)
    //   addExtension: a game's, named `ext.<game>.<verb>`; the game id is the second part, and a game cannot register another's or a core name.
    //
    // The table is filled before the first connection is served, then frozen: after that it is only read, so it needs no lock, and a later registration is an error.
    class MethodTable final : public MethodSource {
    public:
        // Each throws std::invalid_argument with what is wrong, and leaves the table as it was.
        void addCore(Method method);
        void addExtension(const std::string& game, Method method);

        // After this, adding is refused. Call it once the engine has registered everything and before connections are accepted.
        void freeze() noexcept { frozen_.store(true); }
        [[nodiscard]] bool frozen() const noexcept { return frozen_.load(); }

        [[nodiscard]] const Method* find(std::string_view name) const override;
        [[nodiscard]] std::vector<const Method*> list() const override;

    private:
        void add(Method method);

        std::map<std::string, Method, std::less<>> methods_;
        std::atomic<bool> frozen_{false};
    };

    // Everything wrong with a method as a table would see it (the list is empty when it would be accepted). Public so that a test can check a method without a table.
    [[nodiscard]] std::vector<std::string> checkMethod(const Method& method);

    // The contract test: calls the handler of every method with the params of each of its examples (as a controller), and checks that the answer fits the method's result schema.
    // Returns what failed, one line each (empty when all is well). A handler that needs a world is given one by the test that calls this. `skip` leaves out methods that cannot run here.
    [[nodiscard]] std::vector<std::string> checkExamples(const MethodSource& source, const std::function<bool(const Method&)>& skip = {});

    // The reference of every method as a markdown document: for each, what it does, who may call it, its params and result, its errors and its examples. Generated, never edited by hand.
    [[nodiscard]] std::string referenceMarkdown(const MethodSource& source);

} // Lens::Internal::Inspect
