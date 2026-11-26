#include "engine/OverlayContent.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <cmath>
#include "engine/OverlayFont.hpp"

namespace Lens::Internal {

    namespace {

        // A frame time is good under 17 ms (60 frames a second), acceptable under 34 ms (30), bad beyond.
        OverlayColor frameTimeColor(double milliseconds)
        {
            LENS_LOG_BEGIN(debug, "frameTimeColor", milliseconds);
            if (milliseconds <= 17.0) LENS_RETURN(debug, "frameTimeColor", OverlayColor{90, 200, 100, 255});
            if (milliseconds <= 34.0) LENS_RETURN(debug, "frameTimeColor", OverlayColor{235, 200, 70, 255});
            LENS_RETURN(debug, "frameTimeColor", OverlayColor{230, 80, 70, 255});
        }

    } // namespace

    void OverlayBuilder::quad(float x, float y, float width, float height, float u0, float v0, float u1, float v1, OverlayColor color)
    {
        LENS_LOG_BEGIN(trace, "OverlayBuilder::quad", x, y, width, height, u0, v0, u1, v1, color);
        vertices_.push_back({x, y, u0, v0, color.r, color.g, color.b, color.a});
        vertices_.push_back({x + width, y, u1, v0, color.r, color.g, color.b, color.a});
        vertices_.push_back({x + width, y + height, u1, v1, color.r, color.g, color.b, color.a});
        vertices_.push_back({x, y + height, u0, v1, color.r, color.g, color.b, color.a});
        LENS_LOG_END(trace, "OverlayBuilder::quad");
    }

    void OverlayBuilder::atlasQuad(float x, float y, const BakedGlyph& rect, const OverlayFont& font, OverlayColor color)
    {
        LENS_LOG_BEGIN(trace, "OverlayBuilder::atlasQuad", x, y, rect, font, color);
        const auto width = static_cast<float>(font.atlas().width);
        const auto height = static_cast<float>(font.atlas().height);
        quad(x, y, rect.x1 - rect.x0, rect.y1 - rect.y0, rect.x0 / width, rect.y0 / height, rect.x1 / width, rect.y1 / height, color);
        LENS_LOG_END(trace, "OverlayBuilder::atlasQuad");
    }

    void OverlayBuilder::rect(float x, float y, float width, float height, OverlayColor color, const OverlayFont& font)
    {
        LENS_LOG_BEGIN(trace, "OverlayBuilder::rect", x, y, width, height, color, font);
        const BakedGlyph solid = font.solid();
        const auto atlasWidth = static_cast<float>(font.atlas().width);
        const auto atlasHeight = static_cast<float>(font.atlas().height);
        quad(x, y, width, height, solid.x0 / atlasWidth, solid.y0 / atlasHeight, solid.x1 / atlasWidth, solid.y1 / atlasHeight, color);
        LENS_LOG_END(trace, "OverlayBuilder::rect");
    }

    void OverlayBuilder::text(float x, float y, const OverlayFont& font, std::string_view text, OverlayColor color)
    {
        LENS_LOG_BEGIN(trace, "OverlayBuilder::text", x, y, font, text, color);
        const float baseline = std::round(y + font.ascent());
        float pen = x; // the advance may be a fraction of a pixel; each letter is rounded on its own, so spacing stays even
        for (const char character : text) {
            const BakedGlyph* glyph = font.glyph(character);
            // A letter's picture sits at a whole-pixel position, so one atlas pixel lands on exactly one screen pixel.
            if (glyph != nullptr && glyph->x1 > glyph->x0 && glyph->y1 > glyph->y0) {
                atlasQuad(std::round(pen + glyph->xOffset), baseline + std::round(glyph->yOffset), *glyph, font, color);
            }
            pen += font.advance();
        }
        LENS_LOG_END(trace, "OverlayBuilder::text");
    }

    std::string formatBytes(uint64_t bytes)
    {
        LENS_LOG_BEGIN(trace, "formatBytes", bytes);
        constexpr double kilo = 1024.0;
        const auto value = static_cast<double>(bytes);
        if (value < kilo) LENS_RETURN(trace, "formatBytes", std::format("{} B", bytes));
        if (value < kilo * kilo) LENS_RETURN(trace, "formatBytes", std::format("{:.1f} KB", value / kilo));
        if (value < kilo * kilo * kilo) LENS_RETURN(trace, "formatBytes", std::format("{:.1f} MB", value / (kilo * kilo)));
        LENS_RETURN(trace, "formatBytes", std::format("{:.2f} GB", value / (kilo * kilo * kilo)));
    }

    std::string formatCount(uint64_t count)
    {
        LENS_LOG_BEGIN(trace, "formatCount", count);
        if (count < 1000) LENS_RETURN(trace, "formatCount", std::format("{}", count));
        if (count < 1'000'000) LENS_RETURN(trace, "formatCount", std::format("{:.1f}K", static_cast<double>(count) / 1000.0));
        LENS_RETURN(trace, "formatCount", std::format("{:.1f}M", static_cast<double>(count) / 1'000'000.0));
    }

    std::vector<std::string> overlayLines(const EngineStats& stats, const OverlayInfo& info)
    {
        LENS_LOG_BEGIN(trace, "overlayLines", stats, info);
        const FrameTimeStats& frame = stats.frameTime;
        const StageTimes& stages = stats.stages;
        const MemoryStats& memory = stats.memory;

        std::vector<std::string> lines;
        lines.push_back(std::format("Lens {} | {}", info.version, info.gpu));
        lines.push_back(std::format("{} | vsync {}", info.backend, info.vsync));
        lines.push_back(std::format("{:.1f} fps | {:.2f} ms", stats.fps, frame.average));
        lines.push_back(std::format("min {:.2f} | max {:.2f} | 1% low {:.2f} ms", frame.minimum, frame.maximum, frame.onePercentLow));
        // -- the graph goes here --
        lines.push_back(std::format("events {:.2f} | entities {:.2f} ms", stages.events, stages.entities));
        lines.push_back(std::format("acquire {:.2f} | record {:.2f} | present {:.2f} ms", stages.acquire, stages.record, stages.present));
        if (stats.gpuPassCount > 0) {
            // "gpu Frame 0.52 | Scene 0.31 | Overlay 0.04 ms": the first is all of the frame, the others are parts of it.
            std::string gpu = "gpu";
            for (uint32_t i = 0; i < stats.gpuPassCount; ++i) {
                gpu += std::format("{}{} {:.2f}", i == 0 ? " " : " | ", stats.gpuPasses[i].name, stats.gpuPasses[i].milliseconds);
            }
            lines.push_back(gpu + " ms");
        }
        lines.push_back(std::format("draws {} | triangles {}", stats.drawCalls, formatCount(stats.triangles)));
        lines.push_back(std::format("entities {} | meshes {} | materials {}", stats.entities, stats.meshes, stats.materials));
        if (memory.gpuBudget > 0) {
            lines.push_back(std::format("gpu memory {} of {}", formatBytes(memory.gpuUsed), formatBytes(memory.gpuBudget)));
        } else {
            lines.push_back(std::format("gpu memory {}", formatBytes(memory.gpuUsed)));
        }
        lines.push_back(std::format("  meshes {} | textures {}", formatBytes(memory.meshBytes), formatBytes(memory.textureBytes)));
        lines.push_back(std::format("process {} | cpu {:.2f} cores", formatBytes(memory.process), stats.cpuLoad));
        { LENS_LOG_END(trace, "overlayLines", lines); return lines; }
    }

    int overlayFontHeight(float contentScale, float overlayScale)
    {
        LENS_LOG_BEGIN(trace, "overlayFontHeight", contentScale, overlayScale);
        constexpr float defaultPoints = 12.0f;
        const float scale = (std::isnan(contentScale) || contentScale <= 0.0f ? 1.0f : contentScale) * (std::isnan(overlayScale) || overlayScale <= 0.0f ? 1.0f : overlayScale);
        const int height = std::clamp(static_cast<int>(std::lround(defaultPoints * scale)), 8, 128); // a copy: see docs/logging.md
        LENS_RETURN(trace, "overlayFontHeight", height);
    }

    void buildOverlay(OverlayBuilder& builder, const StatsCollector& collector, const OverlayInfo& info, const OverlayFont& font)
    {
        LENS_LOG_BEGIN(trace, "buildOverlay", builder, collector, info, font);
        const std::vector<std::string> lines = overlayLines(collector.stats(), info);
        const float lineHeight = font.lineHeight();
        const float padding = std::round(lineHeight * 0.5f);
        const float margin = std::round(lineHeight * 0.5f);

        // The panel is as wide as the widest line; the graph spans the same width.
        float widest = 0.0f;
        for (const std::string& line : lines) widest = std::max(widest, font.textWidth(line));
        for (const std::string& line : info.controls) widest = std::max(widest, font.textWidth(line));
        const float barWidth = std::max(1.0f, std::floor(widest / static_cast<float>(StatsCollector::historySize)));
        const float graphWidth = barWidth * static_cast<float>(StatsCollector::historySize);
        const float contentWidth = std::max(widest, graphWidth);
        const float graphHeight = std::round(lineHeight * 2.5f);

        const float panelWidth = contentWidth + 2.0f * padding;
        const float controlsHeight = info.controls.empty() ? 0.0f : lineHeight * 0.5f + static_cast<float>(info.controls.size()) * lineHeight;
        const float panelHeight = static_cast<float>(lines.size()) * lineHeight + graphHeight + lineHeight * 0.25f + controlsHeight + 2.0f * padding;
        builder.rect(margin, margin, panelWidth, panelHeight, {0, 0, 0, 170}, font);

        const float textLeft = margin + padding;
        float y = margin + padding;
        const OverlayColor textColor{235, 235, 235, 255};

        for (size_t i = 0; i < lines.size(); ++i) {
            builder.text(textLeft, y, font, lines[i], textColor);
            y += lineHeight;

            if (i + 1 == overlayGraphAfter) { // the frame-time graph, between the two groups of lines
                const float graphBottom = y + graphHeight;
                constexpr double fullScaleMs = 34.0; // the graph shows 0 to 34 milliseconds, and a bar is cut off there
                const auto barHeight = [&](double ms) {
                    return static_cast<float>(std::min(ms, fullScaleMs) / fullScaleMs) * graphHeight;
                };
                // A thin line at 60 FPS (16.7 ms), so it is easy to see which frames made it.
                builder.rect(textLeft, graphBottom - barHeight(1000.0 / 60.0), graphWidth, 1.0f, {120, 120, 120, 200}, font);
                for (size_t bar = 0; bar < collector.historyCount(); ++bar) {
                    const double ms = collector.historyAt(bar);
                    const float height = std::max(barHeight(ms), 1.0f);
                    builder.rect(textLeft + static_cast<float>(bar) * barWidth, graphBottom - height, barWidth, height, frameTimeColor(ms), font);
                }
                y = graphBottom + lineHeight * 0.25f;
            }
        }

        // The controls, set apart from the numbers and in another colour.
        y += lineHeight * 0.5f;
        for (const std::string& line : info.controls) {
            builder.text(textLeft, y, font, line, {150, 190, 230, 255});
            y += lineHeight;
        }
        LENS_LOG_END(trace, "buildOverlay");
    }

} // Lens::Internal
