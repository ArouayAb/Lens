#pragma once

#include <cstdint>
#include <lens/profiling/Profiler.hpp>
#include <lens/profiling/Stats.hpp>
#include <string>
#include <string_view>
#include <vector>
#include "engine/fonts/OverlayFont.hpp"
#include "engine/overlay/OverlaySink.hpp"
#include "engine/stats/StatsCollector.hpp"
#include "rhi/Types.hpp"

namespace Lens::Internal {

    struct OverlayColor {
        uint8_t r{255}, g{255}, b{255}, a{255};
    };

    // One corner of one of the overlay's rectangles: where it is in pixels, where to look in the font atlas, its colour.
    struct OverlayVertex {
        float x, y;
        float u, v;
        uint8_t r, g, b, a;
    };
    static_assert(sizeof(OverlayVertex) == 20, "the overlay pipeline's vertex layout assumes 20 bytes per vertex");

    // Collects the rectangles of the overlay (text is one rectangle per letter) as vertices, four per rectangle.
    // Positions are in pixels from the top left of the picture. It knows nothing about graphics: it can be tested alone.
    class OverlayBuilder {
    public:
        void clear() { vertices_.clear(); }

        // A flat rectangle; needs the font only for the position of its solid block in the atlas.
        void rect(float x, float y, float width, float height, OverlayColor color, const GlyphSheet& font);
        // Draws `text` with the top left of its line at (x, y), in this font (letters are drawn one atlas pixel to one
        // screen pixel, at whole-pixel positions, so they stay crisp). Characters the font does not have are left blank. A new line starts under the last,
        // one line height lower.
        void text(float x, float y, const GlyphSheet& font, std::string_view text, OverlayColor color);

        [[nodiscard]] const std::vector<OverlayVertex>& vertices() const { return vertices_; }
        [[nodiscard]] size_t quadCount() const { return vertices_.size() / 4; }
        // Keeps the first `quads` rectangles and drops the rest.
        void truncate(size_t quads) { if (quads * 4 < vertices_.size()) vertices_.resize(quads * 4); }

    private:
        void quad(float x, float y, float width, float height, float u0, float v0, float u1, float v1, OverlayColor color);
        void atlasQuad(float x, float y, const BakedGlyph& rect, const GlyphSheet& font, OverlayColor color);

        std::vector<OverlayVertex> vertices_;
    };

    // Words about the engine that are not numbers.
    struct OverlayInfo {
        std::string version;
        std::string gpu;
        std::string backend;
        std::string vsync;
        // The game's controls (and the overlay key), as lines of text, shown under the numbers.
        std::vector<std::string> controls;
    };

    // "512 B", "1.5 KB", "12.3 MB", "2.00 GB".
    [[nodiscard]] std::string formatBytes(uint64_t bytes);
    // "950", "1.2K", "3.4M".
    [[nodiscard]] std::string formatCount(uint64_t count);

    // The lines of text of the overlay, top to bottom. The first `overlayGraphAfter` lines are shown above the frame-time
    // graph and the rest below it.
    inline constexpr size_t overlayGraphAfter = 4;
    [[nodiscard]] std::vector<std::string> overlayLines(const EngineStats& stats, const OverlayInfo& info);

    // The overlay has pages, one after the other: the first is the frame (times, counters, memory); then where the CPU time went (the profiler's scopes),
    // the GPU's times and what each pass drew, and the physics. The top of the panel (the version, the frame rate and the frame-time graph) is on every page.
    // The last page lists every topic of the telemetry core that has been seen, with its latest figure (from the registry, so a new topic needs no code here).
    enum class OverlayPage : uint8_t { Frame, Scopes, Gpu, Physics, Topics };
    inline constexpr size_t overlayPageCount = 5;
    [[nodiscard]] const char* overlayPageName(OverlayPage page);
    [[nodiscard]] OverlayPage nextOverlayPage(OverlayPage page);

    // What the overlay is showing besides the statistics.
    struct OverlayView {
        OverlayPage page{OverlayPage::Frame};
        const Profiler* profiler{nullptr}; // the scopes page and the marks on the graph need it; without one they say the profiler is off
        const OverlaySink* topics{nullptr}; // the topics page needs it; without one it says there is none
        bool pageLine{false};              // show which page this is, under the graph
    };

    // One line of a page, with an optional bar drawn behind it: `bar` is the share of the panel's width it fills, from 0 to 1 (negative for no bar).
    struct OverlayLine {
        std::string text;
        float bar{-1.0f};
    };

    // The lines of a page other than the frame's, from the numbers and the profiler.
    [[nodiscard]] std::vector<OverlayLine> overlayPageLines(OverlayPage page, const EngineStats& stats, const OverlayView& view);

    // The size of the overlay's font in pixels. It depends on the screen's pixel density (`contentScale`: 1 on an ordinary
    // screen, 2 on a Retina screen) and the user's `overlayScale`, and not on the size of the picture or the window, so the text
    // is the same size, and drawn from the same font, in a window, borderless or in a screenshot: 12 points by default.
    [[nodiscard]] int overlayFontHeight(float contentScale, float overlayScale = 1.0f);

    // Lays out the whole overlay (a translucent panel, the text and the frame-time graph) with this font, showing the page of `view`. The panel sits in the
    // top left corner of the picture. Frames slower than the profiler's hitch threshold are marked on the graph.
    void buildOverlay(OverlayBuilder& builder, const StatsCollector& collector, const OverlayInfo& info, const GlyphSheet& sheet, const OverlayView& view = {});

} // Lens::Internal
