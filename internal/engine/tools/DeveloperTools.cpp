#include "engine/tools/DeveloperTools.hpp"

#include <format>
#include "platform/input/KeyNames.hpp"

namespace Lens::Internal {

    DeveloperTools::DeveloperTools(const StatsCollector& stats, DeveloperWindow* window, const Rhi::RenderTarget* target, std::string title,
                                   OverlayInfo info, const Profiler* profiler, Telemetry* telemetry) :
        stats_(stats), window_(window), target_(target), title_(std::move(title)), info_(std::move(info)), profiler_(profiler), telemetry_(telemetry)
    {
        if (telemetry_ != nullptr) sink_ = std::make_unique<OverlaySink>(telemetry_->topics());
    }

    DeveloperTools::~DeveloperTools()
    {
        updateTopicsSink(false);
    }

    void DeveloperTools::updateTopicsSink(bool wanted)
    {
        if (telemetry_ == nullptr || wanted == sinkAdded_) return;
        if (wanted) telemetry_->addSink(*sink_);
        else telemetry_->removeSink(*sink_);
        sinkAdded_ = wanted;
    }

    void DeveloperTools::setControlHints(const ControlHint* hints, size_t count, const DeveloperSettings& developer)
    {
        hints_.clear();
        if (hints != nullptr) {
            for (size_t i = 0; i < count; ++i) {
                hints_.push_back({hints[i].keys != nullptr ? hints[i].keys : "", hints[i].description != nullptr ? hints[i].description : ""});
            }
        }
        refresh(developer);
    }

    void DeveloperTools::setActionHints(std::vector<ControlHintEntry> hints, const DeveloperSettings& developer)
    {
        actionHints_ = std::move(hints);
        refresh(developer);
    }

    void DeveloperTools::refresh(const DeveloperSettings& developer)
    {
        // Debug drawing is a developer tool too: it follows the master switch (and its own setting), and is dropped quickly when off.
        debug_.setEnabled(developer.enabled && developer.debugDraw);

        // Nothing of the developer tools is visible while they are off.
        std::vector<ControlHintEntry> entries;
        if (developer.enabled) {
            if (developer.overlayKey != Key::Count) {
                entries.push_back({keyName(developer.overlayKey), "overlay"});
                if (developer.overlayPageKey != Key::Count) entries.push_back({keyName(developer.overlayPageKey), "overlay page"});
            }
            entries.insert(entries.end(), actionHints_.begin(), actionHints_.end());
            entries.insert(entries.end(), hints_.begin(), hints_.end());
        }
        constexpr size_t overlayLineWidth = 46; // about as wide as the widest line of numbers
        info_.controls = controlsLines(entries, overlayLineWidth);
        if (window_) {
            window_->setTitleSuffix(controlsTitleSuffix(entries));
        }
    }

    bool DeveloperTools::overlayKeyPressed(const DeveloperSettings& developer, const Input& input) const
    {
        return developer.enabled && developer.overlayKey != Key::Count && input.wasPressed(developer.overlayKey);
    }

    bool DeveloperTools::overlayPageKeyPressed(const DeveloperSettings& developer, const Input& input) const
    {
        return developer.enabled && developer.overlay && developer.overlayPageKey != Key::Count && input.wasPressed(developer.overlayPageKey);
    }

    void DeveloperTools::frameStarted(double deltaSeconds, const DeveloperSettings& developer)
    {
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
    }

    const OverlayFrame* DeveloperTools::overlayFrame(const DeveloperSettings& developer)
    {
        const bool shown = developer.enabled && developer.overlay;
        updateTopicsSink(shown && page_ == OverlayPage::Topics);
        if (!shown) {
            return static_cast<const OverlayFrame*>(nullptr);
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
        frame_ = {&stats_, &info_, window_ ? window_->contentScale() : 1.0f, developer.overlayScale, {page_, profiler_, sink_.get(), true}};
        const OverlayFrame* result = &frame_;
        return result;
    }

} // Lens::Internal
