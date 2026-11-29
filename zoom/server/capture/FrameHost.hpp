#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>
#include "zoom/server/capture/Image.hpp"

namespace Zoom {

    // What the capture and measure methods need from an engine, and nothing more: a picture of the scene as it is now, a way to make it a PNG, the size to use when none is asked for, and the engine's own numbers
    // about the last frame. The engine implements it (for Lens: internal/engine/zoom/ZoomFrameAdapter.hpp); the tests implement it with a small fake. Called on the engine's thread, between two frames.
    class FrameHost {
    public:
        virtual ~FrameHost() = default;

        // Empty when pictures can be made; otherwise why not (for example "this engine draws nothing: it runs on the null backend"). The methods then answer `unsupported` with this text.
        [[nodiscard]] virtual std::string unsupportedReason() const = 0;

        // The scene as it is now, drawn at this size. It is a render of the scene (the same way the engine makes a screenshot), not the pixels the window showed. Throws std::exception, saying why, when it cannot.
        [[nodiscard]] virtual Image capture(uint32_t width, uint32_t height) = 0;

        // The size of the engine's window, or a fixed one without a window. A call that gives no size draws at this size, brought down to fit a reasonable picture (see CaptureMethods).
        [[nodiscard]] virtual Size defaultSize() const = 0;

        [[nodiscard]] virtual std::vector<uint8_t> encodePng(const Image& image) const = 0;

        // The golden picture of that name (see isGoldenName), or nothing when there is none. The engine keeps goldens in one folder of its own choosing and reads nothing outside it. Throws std::exception, saying why, when
        // there is one that cannot be read.
        [[nodiscard]] virtual std::optional<Image> loadGolden(const std::string& name) const = 0;

        // Keeps `image` as the golden picture of that name, replacing one that is there. Throws std::exception, saying why, when it cannot.
        virtual void saveGolden(const std::string& name, const Image& image) = 0;

        // The engine's numbers about its last frame (times, draw calls, memory...), as it chooses to say them.
        [[nodiscard]] virtual nlohmann::json frameStats() const = 0;
    };

} // Zoom
