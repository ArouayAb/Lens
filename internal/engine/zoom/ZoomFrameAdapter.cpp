#include "engine/zoom/ZoomFrameAdapter.hpp"

#include <stdexcept>
#include <vector>
#include "platform/files/ImageIO.hpp"
#include "util/files/Pixels.hpp"

namespace Lens::Internal {

    namespace {

        // The size of a picture when there is no window to take it from.
        constexpr uint32_t fallbackPictureWidth = 1280;
        constexpr uint32_t fallbackPictureHeight = 720;

    } // namespace

    std::string ZoomFrameAdapter::unsupportedReason() const
    {
        if (engine_.backend() == Backend::Null) return "this engine runs on the null backend, which draws nothing: start the program with a GPU backend (no --backend null)";
        return {};
    }

    Zoom::Image ZoomFrameAdapter::capture(uint32_t width, uint32_t height)
    {
        Zoom::Image image;
        image.width = width;
        image.height = height;
        image.rgba.resize(rgbaByteCount(width, height));
        if (!engine_.renderToImage({static_cast<int>(width), static_cast<int>(height)}, image.rgba.data(), image.rgba.size())) throw std::runtime_error(lastError());
        return image;
    }

    Zoom::Size ZoomFrameAdapter::defaultSize() const
    {
        if (window_ != nullptr) {
            const SizeI size = window_->size();
            if (size.width > 0 && size.height > 0) return {static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
        }
        return {fallbackPictureWidth, fallbackPictureHeight};
    }

    std::vector<uint8_t> ZoomFrameAdapter::encodePng(const Zoom::Image& image) const
    {
        ImageData data;
        data.width = image.width;
        data.height = image.height;
        data.pixels = image.rgba;
        return Lens::encodePng(data);
    }

    nlohmann::json ZoomFrameAdapter::frameStats() const
    {
        using Json = nlohmann::json;
        const EngineStats& s = engine_.stats();
        Json passes = Json::array();
        for (uint32_t i = 0; i < s.passCount && i < maxPassStats; ++i) {
            passes.push_back({{"name", s.passes[i].name}, {"drawCalls", s.passes[i].drawCalls}, {"triangles", s.passes[i].triangles}, {"entitiesSeen", s.passes[i].entitiesSeen}, {"entitiesDrawn", s.passes[i].entitiesDrawn}});
        }
        Json gpu = Json::array();
        for (uint32_t i = 0; i < s.gpuPassCount && i < maxGpuPasses; ++i) gpu.push_back({{"name", s.gpuPasses[i].name}, {"milliseconds", s.gpuPasses[i].milliseconds}});
        return {{"frames", s.frame},
                {"fps", s.fps},
                {"frameMs", {{"latest", s.frameTime.latest}, {"average", s.frameTime.average}, {"minimum", s.frameTime.minimum}, {"maximum", s.frameTime.maximum}, {"onePercentLow", s.frameTime.onePercentLow}}},
                {"stagesMs", {{"events", s.stages.events}, {"entities", s.stages.entities}, {"acquire", s.stages.acquire}, {"record", s.stages.record}, {"present", s.stages.present}}},
                {"gpuPasses", gpu},
                {"drawCalls", s.drawCalls},
                {"triangles", s.triangles},
                {"passes", passes},
                {"entities", s.entities},
                {"meshes", s.meshes},
                {"materials", s.materials},
                {"memory", {{"gpuUsed", s.memory.gpuUsed}, {"gpuBudget", s.memory.gpuBudget}, {"meshBytes", s.memory.meshBytes}, {"textureBytes", s.memory.textureBytes}, {"process", s.memory.process}}},
                {"physics", {{"bodies", s.physics.bodies}, {"awakeBodies", s.physics.awakeBodies}, {"steps", s.physics.steps}, {"stepMs", s.physics.stepMs}, {"threads", s.physics.threads}}},
                {"cpuLoad", s.cpuLoad}};
    }

} // Lens::Internal
