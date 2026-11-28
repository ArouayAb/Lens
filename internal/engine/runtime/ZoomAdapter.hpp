#pragma once

#include "engine/common/FrameLoop.hpp"
#include "engine/physics/RigidBodyWorld.hpp"
#include "engine/scene/SceneImpl.hpp"
#include <lens/app/Engine.hpp>
#include "engine/telemetry/Telemetry.hpp"
#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/session/SessionHost.hpp"
#include "platform/window/GlfwWindow.hpp"

namespace Lens::Internal {

    // What the inspection server asks of a running engine (the part of the engine it may touch, on the engine's thread): the frame counter and the clock, quitting, keeping the window alive while the engine is
    // held between frames, and a hash of the state. This file is built only with LENS_INSPECT.
    //
    // What the hash covers, so that nobody reads more into it than it says:
    //   world:   every entity (by id, in the order of ids): its id, name, parent, and Transform (position, rotation, scale). Not its components, assets, materials or the canvas.
    //   physics: every entity that has a body: its id and velocity; and how many bodies there are and how many are awake. Positions are in the world hash (the Transform) as the engine writes them back.
    //   all:     the two together.
    // Not covered: the GPU, the sound, particles, anything a game keeps in its own objects. A game that wants its own state in the picture adds an `ext.<game>.hash`.
    class ZoomAdapter final : public Zoom::SessionHost, public Zoom::FrameHost {
    public:
        ZoomAdapter(Engine& engine, FrameLoop& frame, const SceneImpl& scene, const RigidBodyWorld& bodies, GlfwWindow* window, Telemetry& telemetry) :
        engine_(engine), frame_(frame), scene_(scene), bodies_(bodies), window_(window), telemetry_(telemetry)
    {
        telemetry_.setMode(TelemetryMode::Armed); // a tool is connected: the topics that run in Armed start
    }

        [[nodiscard]] uint64_t frame() const override { return frame_.frameCount(); }
        [[nodiscard]] double time() const override { return frame_.time(); }
        [[nodiscard]] double deltaTime() const override { return frame_.deltaTime(); }
        void setManualDelta(std::optional<double> seconds) override { frame_.setManualDelta(seconds); }
        void requestQuit() override { frame_.requestQuit(); }
        [[nodiscard]] bool quitRequested() const override { return frame_.quitRequested() || (window_ != nullptr && window_->closeRequested()); }
        void keepAlive() override
        {
            if (window_ != nullptr) window_->pollEvents();
        }
        [[nodiscard]] uint64_t hash(Zoom::HashScope scope) const override;
        // Armed always; Watch and Deep once the engine has a topic whose level is above Armed.
        [[nodiscard]] std::vector<Zoom::InspectMode> supportedModes() const override;
        void modeChanged(Zoom::InspectMode mode) override;

        // What the capture and measure methods use: the scene drawn into a picture by the engine's own `renderToImage` (the way a screenshot is made, with a window or without), the numbers of `stats()`, and PNG encoding.
        [[nodiscard]] std::string unsupportedReason() const override;
        [[nodiscard]] Zoom::Image capture(uint32_t width, uint32_t height) override;
        [[nodiscard]] Zoom::Size defaultSize() const override;
        [[nodiscard]] std::vector<uint8_t> encodePng(const Zoom::Image& image) const override;
        [[nodiscard]] nlohmann::json frameStats() const override;

    private:
        Engine& engine_;
        FrameLoop& frame_;
        const SceneImpl& scene_;
        const RigidBodyWorld& bodies_;
        GlfwWindow* window_;
        Telemetry& telemetry_;
    };

} // Lens::Internal
