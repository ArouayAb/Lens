#pragma once

#include "engine/common/FrameLoop.hpp"
#include "engine/physics/RigidBodyWorld.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "platform/window/GlfwWindow.hpp"
#include "zoom/server/session/SessionHost.hpp"

namespace Lens::Internal {

    // What the session methods of the inspection server ask of a running engine (the part of it they may touch, on the engine's thread): the frame counter and the clock, quitting, keeping the window alive
    // while the engine is held between frames, a hash of the state, and the inspect mode. Built only with LENS_INSPECT.
    //
    // What the hash covers, so that nobody reads more into it than it says:
    //   world:   every entity (by id, in the order of ids): its id, name, parent, and Transform (position, rotation, scale). Not its components, assets, materials or the canvas.
    //   physics: every entity that has a body: its id and velocity; and how many bodies there are and how many are awake. Positions are in the world hash (the Transform) as the engine writes them back.
    //   all:     the two together.
    // Not covered: the GPU, the sound, particles, anything a game keeps in its own objects. A game that wants its own state in the picture adds an `ext.<game>.hash`.
    class ZoomSessionAdapter final : public Zoom::SessionHost {
    public:
        ZoomSessionAdapter(FrameLoop& frame, const SceneImpl& scene, const RigidBodyWorld& bodies, GlfwWindow* window, Telemetry& telemetry) :
            frame_(frame), scene_(scene), bodies_(bodies), window_(window), telemetry_(telemetry)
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

    private:
        FrameLoop& frame_;
        const SceneImpl& scene_;
        const RigidBodyWorld& bodies_;
        GlfwWindow* window_;
        Telemetry& telemetry_;
    };

} // Lens::Internal
