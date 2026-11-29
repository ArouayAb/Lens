// Integration: the contract of every method a real engine registers, generated from what the engine says about itself (hello and describe), with no case written for any method: each example is answered with a result
// that fits the result schema (or an error the method declared), each method refuses params that do not fit its schema as bad_params, and params that are damaged in many ways never get an `internal` error.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <random>
#include <thread>
#include "InspectClient.hpp"
#include "engine/runtime/EngineImpl.hpp"
#include "zoom/server/protocol/Schema.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    constexpr const char* quitMethod = "session.quit";   // ends the engine: called last, and never with damaged params
    constexpr const char* internalName = "internal";
    constexpr size_t hugeTextLength = 5000;
    constexpr int deepNesting = 40;
    constexpr int defaultFuzzRounds = 300;

    struct Described {
        std::string name;
        Json params;
        Json result;
        Json examples;
        std::vector<std::string> errors;
    };

    struct Rig {
        LensTest::InspectClient& tool;
        int id{10};

        Json call(const std::string& method, const Json& params)
        {
            const Json request = {{"id", ++id}, {"method", method}, {"params", params}};
            return tool.call(request.dump());
        }
    };

    std::vector<Described> describeAll(Rig& rig, const Json& hello)
    {
        std::vector<Described> all;
        for (const Json& entry : hello["result"]["methods"]) {
            const std::string name = entry["name"].get<std::string>();
            const Json d = rig.call("describe", {{"method", name}})["result"];
            Described method{name, d["params"], d["result"], d["examples"], {}};
            for (const Json& error : d["errors"]) method.errors.push_back(error.get<std::string>());
            all.push_back(std::move(method));
        }
        return all;
    }

    // Runs a null-backend engine with its server on this thread while `drive` talks to it from another.
    template <typename Drive>
    void withEngine(Drive drive)
    {
        LensTest::SocketFolder folder;
        const std::string path = folder.socket();
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.inspect.socket = path.c_str();
        config.inspect.waitAtStart = true;
        const std::string scenes = (folder.path / "scenes").string(); // the example of scene.save writes a file: into the test's own folder
        config.inspect.sceneDirectory = scenes.c_str();
        EngineImpl engine(config);
        std::thread client([&] {
            LensTest::InspectClient tool(path);
            drive(tool);
        });
        while (engine.beginFrame()) engine.endFrame();
        client.join();
    }

    Json controllerHello(LensTest::InspectClient& tool)
    {
        return tool.call(R"({"id":1,"method":"hello","params":{"client":{"name":"contract"},"protocols":["1.0"],"role":"controller"}})");
    }

    bool declared(const Described& method, const std::string& name) { return std::find(method.errors.begin(), method.errors.end(), name) != method.errors.end(); }

    // A copy of `value` with one of its members (or itself) replaced by something it should not be.
    Json damaged(Json value, std::mt19937& random)
    {
        const Json replacements[] = {nullptr, -1, 1e300, "x", std::string(hugeTextLength, 'x'), Json::array(), Json::object(), true, 4294967296.0, Json::array({Json::array({1})})};
        Json deep = 1;
        for (int i = 0; i < deepNesting; ++i) deep = Json::array({deep});
        const Json replacement = random() % 11 == 0 ? deep : replacements[random() % std::size(replacements)];
        if (!value.is_object() || value.empty() || random() % 4 == 0) return replacement;
        auto member = value.begin();
        std::advance(member, static_cast<long>(random() % value.size()));
        member.value() = random() % 3 == 0 ? damaged(member.value(), random) : replacement;
        return value;
    }

} // namespace

TEST_CASE("every method the engine registers answers its examples with a result that fits its result schema, or an error it declared")
{
    withEngine([](LensTest::InspectClient& tool) {
        Rig rig{tool};
        const std::vector<Described> methods = describeAll(rig, controllerHello(tool));
        REQUIRE(methods.size() >= 15);
        size_t exampleCount = 0;
        for (const Described& method : methods) {
            if (method.name == quitMethod) continue;
            for (const Json& example : method.examples) {
                ++exampleCount;
                INFO("method " << method.name << ", example " << example.dump().substr(0, 200));
                const Json reply = rig.call(method.name, example["params"]);
                if (reply.contains("result")) {
                    CHECK(Zoom::checkValue(method.result, reply["result"], "result").empty());
                } else {
                    REQUIRE(reply.contains("error"));
                    const std::string name = reply["error"]["name"].get<std::string>();
                    CHECK(declared(method, name)); // this engine is on the null backend: a method may say it is unsupported, but only if it declared that
                }
            }
        }
        CHECK(exampleCount >= methods.size() - 6); // nearly every method has an example
        rig.call(quitMethod, Json::object());
    });
}

TEST_CASE("every method refuses params that do not fit its schema as bad_params, before its handler runs")
{
    withEngine([](LensTest::InspectClient& tool) {
        Rig rig{tool};
        const std::vector<Described> methods = describeAll(rig, controllerHello(tool));
        for (const Described& method : methods) {
            if (method.name == quitMethod) continue;
            INFO("method " << method.name);
            const Json unknown = rig.call(method.name, {{"zzNotAParam", 1}});
            REQUIRE(unknown.contains("error"));
            CHECK(unknown["error"]["name"] == "bad_params");
            for (const std::string& required : method.params.value("required", std::vector<std::string>{})) {
                INFO("required " << required << " given as null");
                Json params = Json::object();
                params[required] = nullptr;
                const Json reply = rig.call(method.name, params);
                REQUIRE(reply.contains("error"));
                CHECK(reply["error"]["name"] == "bad_params");
            }
        }
        rig.call(quitMethod, Json::object());
    });
}

TEST_CASE("damaged params, from the examples of every method, never get an internal error and never stop the engine")
{
    const char* rounds = std::getenv("LENS_FUZZ_ROUNDS");
    const char* seed = std::getenv("LENS_FUZZ_SEED");
    const int count = rounds != nullptr ? std::atoi(rounds) : defaultFuzzRounds;
    std::mt19937 random(seed != nullptr ? static_cast<unsigned>(std::atoi(seed)) : 23u);
    withEngine([&](LensTest::InspectClient& tool) {
        Rig rig{tool};
        const std::vector<Described> methods = describeAll(rig, controllerHello(tool));
        std::vector<const Described*> withExamples;
        for (const Described& method : methods) {
            if (method.name != quitMethod && !method.examples.empty()) withExamples.push_back(&method);
        }
        REQUIRE_FALSE(withExamples.empty());
        for (int round = 0; round < count; ++round) {
            const Described& method = *withExamples[random() % withExamples.size()];
            const Json& example = method.examples[random() % method.examples.size()];
            const Json params = damaged(example["params"], random);
            const Json reply = rig.call(method.name, params);
            INFO("method " << method.name << ", params " << params.dump().substr(0, 200));
            REQUIRE((reply.contains("result") || reply.contains("error")));
            if (reply.contains("error")) CHECK(reply["error"]["name"] != internalName);
        }
        CHECK(rig.call("session.state", Json::object()).contains("result")); // still there
        rig.call(quitMethod, Json::object());
    });
}
