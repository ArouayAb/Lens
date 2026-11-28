#pragma once

#include <lens/app/Engine.hpp>
#include <memory>
#include <string>
#include <vector>
#include "engine/input/ControlHints.hpp"
#include "engine/scene/DebugDrawImpl.hpp"
#include "engine/overlay/OverlayContent.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/stats/StatsCollector.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "platform/window/DeveloperWindow.hpp"
#include "rhi/RenderTarget.hpp"

namespace Lens::Internal {

    // What the engine shows the developer: the overlay (numbers, graph, the list of controls), the controls in the window title, the frame rate in
    // the title, and the debug shapes. All of it follows the developer settings and is invisible while they are off. It shows what it is
    // given (the statistics come from StatsRecorder) and does not decide what the settings are.
    //
    // The collector, the window and the target must outlive it. The window and the target are null in a headless engine.
    class DeveloperTools {
    public:
        // `info` holds the words that never change (version, GPU, backend).
        // `profiler` is what the overlay's scopes page reads (null for none, which that page says).
        DeveloperTools(const StatsCollector& stats, DeveloperWindow* window, const Rhi::RenderTarget* target, std::string title, OverlayInfo info,
                       const Profiler* profiler = nullptr, Telemetry* telemetry = nullptr);
        ~DeveloperTools();

        [[nodiscard]] DebugDrawImpl& debug() { return debug_; }

        // The game's list of controls. The engine's own entry (the overlay key) is added when shown.
        void setControlHints(const ControlHint* hints, size_t count, const DeveloperSettings& developer);

        // What the actions say about the controls (their keys and descriptions), shown before the game's own hints. Replaces what was given before.
        void setActionHints(std::vector<ControlHintEntry> hints, const DeveloperSettings& developer);

        // The settings changed: the title suffix, the overlay's controls lines and the debug drawing follow the developer switch.
        void refresh(const DeveloperSettings& developer);

        // Whether the overlay key is pressed this frame (and the developer tools are on, because the key does nothing otherwise).
        [[nodiscard]] bool overlayKeyPressed(const DeveloperSettings& developer, const Input& input) const;

        // Whether the key that shows the next page of the overlay is pressed this frame (the developer tools are on and the overlay is shown).
        [[nodiscard]] bool overlayPageKeyPressed(const DeveloperSettings& developer, const Input& input) const;
        void showNextOverlayPage() { page_ = nextOverlayPage(page_); }
        [[nodiscard]] OverlayPage overlayPage() const { return page_; }

        // A frame starts: once per second the window title shows the frame time and the frame rate, if the settings ask for it.
        void frameStarted(double deltaSeconds, const DeveloperSettings& developer);

        // A frame is over: debug shapes last for one frame.
        void frameFinished() { debug_.clear(); }

        // What the overlay shows, brought up to date; nullptr when the overlay is off.
        [[nodiscard]] const OverlayFrame* overlayFrame(const DeveloperSettings& developer);

    private:
        // The topics page needs a sink in the core; it is there only while that page is shown, so a hidden overlay (or another page) costs the core nothing.
        void updateTopicsSink(bool wanted);

        const StatsCollector& stats_;
        DeveloperWindow* window_;
        const Rhi::RenderTarget* target_;
        std::string title_;
        OverlayInfo info_;
        const Profiler* profiler_;
        Telemetry* telemetry_;                 // the core the topics page reads (null: no such page of content)
        std::unique_ptr<OverlaySink> sink_;    // made with the core; in the core only while the topics page is shown
        bool sinkAdded_{false};
        OverlayPage page_{OverlayPage::Frame};
        OverlayFrame frame_;
        std::vector<ControlHintEntry> hints_; // the game's
        std::vector<ControlHintEntry> actionHints_; // the actions'. They come first: they are the controls of the game itself
        DebugDrawImpl debug_;
        uint64_t framesThisSecond_{0};
        double secondTimer_{0.0};
    };

} // Lens::Internal
