#pragma once

#include <filesystem>
#include <lens/app/Engine.hpp>
#include "platform/window/GlfwWindow.hpp"
#include "zoom/server/capture/FrameHost.hpp"

namespace Lens::Internal {

    // What the capture and measure methods of the inspection server ask of the engine: the scene drawn into a picture by the engine's own `renderToImage` (the way a screenshot is made, with a window or
    // without), the size to use when none is asked for, PNG encoding, and the numbers of `stats()`. Built only with LENS_INSPECT.
    class ZoomFrameAdapter final : public Zoom::FrameHost {
    public:
        // `goldens` is the only folder the golden pictures are read from and written to.
        ZoomFrameAdapter(Engine& engine, const GlfwWindow* window, std::filesystem::path goldens) : engine_(engine), window_(window), goldens_(std::move(goldens)) {}

        [[nodiscard]] std::string unsupportedReason() const override;
        [[nodiscard]] Zoom::Image capture(uint32_t width, uint32_t height) override;
        [[nodiscard]] Zoom::Size defaultSize() const override;
        [[nodiscard]] std::vector<uint8_t> encodePng(const Zoom::Image& image) const override;
        [[nodiscard]] std::optional<Zoom::Image> loadGolden(const std::string& name) const override;
        void saveGolden(const std::string& name, const Zoom::Image& image) override;
        [[nodiscard]] nlohmann::json frameStats() const override;

    private:
        Engine& engine_;
        const GlfwWindow* window_;
        std::filesystem::path goldens_;
    };

} // Lens::Internal
