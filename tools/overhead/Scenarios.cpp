#include <map>
#include <stdexcept>
#include "overhead/Scenario.hpp"

namespace Overhead {

    namespace {

        const std::map<std::string, std::function<Scenario()>>& table()
        {
            static const std::map<std::string, std::function<Scenario()>> all{{"telemetry-off", telemetryOffScenario}, {"stats-frame", statsFrameScenario}, {"lights-record", lightsRecordScenario}, {"thumbnail", thumbnailScenario},
#if LENS_INSPECT
                                                                              {"inspect-modes", inspectModesScenario}
#endif
            };
            return all;
        }

    } // namespace

    namespace {

        constexpr size_t workPerFrame = 2000; // the arithmetic of a frame, so that the branches are a share of something
        volatile double workSink = 0.0;

    } // namespace

    void frameWork()
    {
        double x = 1.0;
        for (size_t i = 0; i < workPerFrame; ++i) x = x * 1.0000001 + 0.5;
        workSink = x;
    }

    Scenario makeScenario(const std::string& name)
    {
        const auto found = table().find(name);
        if (found == table().end()) throw std::invalid_argument("unknown scenario " + name + " (there is: " + scenarioNames() + ")");
        return found->second();
    }

    std::string scenarioNames()
    {
        std::string names;
        for (const auto& entry : table()) names += (names.empty() ? "" : ", ") + entry.first;
        return names;
    }

} // Overhead
