#pragma once

#include <lens/app/Engine.hpp>
#include "platform/window/GlfwWindow.hpp"
#include "zoom/server/capture/FrameHost.hpp"

namespace Lens::Internal {

    // What the capture and measure methods of the inspection server ask of the engine: the scene drawn into a picture by the engine's own `renderToImage` (the way a screenshot is made, with a window or
    // without), the size to use when none is asked for, PNG encoding, and the numbers of `stats()`. Built only with LENS_INSPECT.
    class ZoomFrameAdapter final : public Zoom::FrameHost {
    public:
        ZoomFrameAdapter(Engine& engine, const GlfwWindow* window) : engine_(engine), window_(window) {}

        [[nodiscard]] std::string unsupportedReason() const override;
        [[nodiscard]] Zoom::Image capture(uint32_t width, uint32_t height) override;
        [[nodiscard]] Zoom::Size defaultSize() const override;
        [[nodiscard]] std::vector<uint8_t> encodePng(const Zoom::Image& image) const override;
        [[nodiscard]] nlohmann::json frameStats() const override;

    private:
        Engine& engine_;
        const GlfwWindow* window_;
    };

} // Lens::Internal
