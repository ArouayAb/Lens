#include "engine/DeveloperTools.hpp"
#include "util/Log.hpp"

#include <format>
#include "platform/KeyNames.hpp"

namespace Lens::Internal {

    DeveloperTools::DeveloperTools(const StatsCollector& stats, GlfwWindow* window, const Rhi::RenderTarget* target, std::string title,
                                   OverlayInfo info) :
        stats_(stats), window_(window), target_(target), title_(std::move(title)), info_(std::move(info))
    {
        LENS_LOG_BEGIN(info, "DeveloperTools::DeveloperTools", window, target, title);
        info_.vsync = "ON";
        LENS_LOG_END(info, "DeveloperTools::DeveloperTools");
    }

    void DeveloperTools::setControlHints(const ControlHint* hints, size_t count, const DeveloperSettings& developer)
    {
        LENS_LOG_BEGIN(debug, "DeveloperTools::setControlHints", hints, count, developer);
        hints_.clear();
        if (hints != nullptr) {
            for (size_t i = 0; i < count; ++i) {
                hints_.push_back({hints[i].keys != nullptr ? hints[i].keys : "", hints[i].description != nullptr ? hints[i].description : ""});
            }
        }
        refresh(developer);
        LENS_LOG_END(debug, "DeveloperTools::setControlHints");
    }

    void DeveloperTools::refresh(const DeveloperSettings& developer)
    {
        LENS_LOG_BEGIN(debug, "DeveloperTools::refresh", developer);
        // Debug drawing is a developer tool too: it follows the master switch (and its own setting), and is dropped quickly when off.
        debug_.setEnabled(developer.enabled && developer.debugDraw);

        // Nothing of the developer tools is visible while they are off.
        std::vector<ControlHintEntry> entries;
        if (developer.enabled) {
            if (developer.overlayKey != Key::Count) {
                entries.push_back({keyName(developer.overlayKey), "overlay"});
            }
            entries.insert(entries.end(), hints_.begin(), hints_.end());
        }
        constexpr size_t overlayLineWidth = 46; // about as wide as the widest line of numbers
        info_.controls = controlsLines(entries, overlayLineWidth);
        if (window_) {
            window_->setTitleSuffix(controlsTitleSuffix(entries));
        }
        LENS_LOG_END(debug, "DeveloperTools::refresh");
    }

    bool DeveloperTools::overlayKeyPressed(const DeveloperSettings& developer, const Input& input) const
    {
        LENS_LOG_BEGIN(trace, "DeveloperTools::overlayKeyPressed", developer);
        LENS_RETURN(trace, "DeveloperTools::overlayKeyPressed",
                    developer.enabled && developer.overlayKey != Key::Count && input.wasPressed(developer.overlayKey));
    }

    void DeveloperTools::frameStarted(double deltaSeconds, const DeveloperSettings& developer)
    {
        LENS_LOG_BEGIN(trace, "DeveloperTools::frameStarted", deltaSeconds, developer);
        if (developer.frameRateInTitle && window_) {
            ++framesThisSecond_;
            secondTimer_ += deltaSeconds;
            if (secondTimer_ >= 1.0) {
                const double fps = static_cast<double>(framesThisSecond_) / secondTimer_;
                window_->setTitle(std::format("{} [{:.2f} ms - {:.0f} FPS]", title_, 1000.0 / fps, fps).c_str());
                framesThisSecond_ = 0;
                secondTimer_ = 0.0;
            }
        }
        LENS_LOG_END(trace, "DeveloperTools::frameStarted");
    }

    const OverlayFrame* DeveloperTools::overlayFrame(const DeveloperSettings& developer)
    {
        LENS_LOG_BEGIN(trace, "DeveloperTools::overlayFrame", developer);
        if (!developer.enabled || !developer.overlay) {
            LENS_RETURN(trace, "DeveloperTools::overlayFrame", static_cast<const OverlayFrame*>(nullptr));
        }
        const char* vsync = "ON";
        if (target_) {
            switch (target_->vsync()) {
                case Rhi::VsyncMode::Off: vsync = "OFF"; break;
                case Rhi::VsyncMode::On: vsync = "ON"; break;
                case Rhi::VsyncMode::LowLatency: vsync = "LOW LATENCY"; break;
            }
        }
        info_.vsync = vsync;
        // The text is sized by the screen's pixel density, not by the size of the picture: the same on every screen and in every mode.
        // A picture without a window (renderToImage in a headless engine) has a density of 1.
        frame_ = {&stats_, &info_, window_ ? window_->contentScale() : 1.0f, developer.overlayScale};
        const OverlayFrame* result = &frame_;
        LENS_RETURN(trace, "DeveloperTools::overlayFrame", result);
    }

} // Lens::Internal
