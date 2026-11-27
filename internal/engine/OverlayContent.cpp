#include "engine/OverlayContent.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <cmath>
#include "engine/OverlayFont.hpp"

namespace Lens::Internal {

    namespace {

        // A frame time is good under 17 ms (60 frames a second), acceptable under 34 ms (30), bad beyond.
        constexpr double goodFrameMilliseconds = 17.0;
        constexpr double acceptableFrameMilliseconds = 34.0;
        constexpr double targetFrameMilliseconds = 1000.0 / 60.0; // where the graph draws its line
        constexpr OverlayColor goodColor{90, 200, 100, 255};
        constexpr OverlayColor acceptableColor{235, 200, 70, 255};
        constexpr OverlayColor badColor{230, 80, 70, 255};

        OverlayColor frameTimeColor(double milliseconds)
        {
            if (milliseconds <= goodFrameMilliseconds) return goodColor;
            if (milliseconds <= acceptableFrameMilliseconds) return acceptableColor;
            return badColor;
        }

    } // namespace

    void OverlayBuilder::quad(float x, float y, float width, float height, float u0, float v0, float u1, float v1, OverlayColor color)
    {
        vertices_.push_back({x, y, u0, v0, color.r, color.g, color.b, color.a});
        vertices_.push_back({x + width, y, u1, v0, color.r, color.g, color.b, color.a});
        vertices_.push_back({x + width, y + height, u1, v1, color.r, color.g, color.b, color.a});
        vertices_.push_back({x, y + height, u0, v1, color.r, color.g, color.b, color.a});
    }

    void OverlayBuilder::atlasQuad(float x, float y, const BakedGlyph& rect, const GlyphSheet& sheet, OverlayColor color)
    {
        quad(x, y, rect.x1 - rect.x0, rect.y1 - rect.y0, (sheet.x + rect.x0) / sheet.width, (sheet.y + rect.y0) / sheet.height,
             (sheet.x + rect.x1) / sheet.width, (sheet.y + rect.y1) / sheet.height, color);
    }

    void OverlayBuilder::rect(float x, float y, float width, float height, OverlayColor color, const GlyphSheet& sheet)
    {
        const BakedGlyph solid = sheet.font->solid();
        quad(x, y, width, height, (sheet.x + solid.x0) / sheet.width, (sheet.y + solid.y0) / sheet.height, (sheet.x + solid.x1) / sheet.width,
             (sheet.y + solid.y1) / sheet.height, color);
    }

    void OverlayBuilder::text(float x, float y, const GlyphSheet& sheet, std::string_view text, OverlayColor color)
    {
        const OverlayFont& font = *sheet.font;
        float lineTop = y;
        float pen = x; // the advance may be a fraction of a pixel; each letter is rounded on its own, so spacing stays even
        for (const char character : text) {
            if (character == '\n') {
                lineTop += font.lineHeight();
                pen = x;
                continue;
            }
            const BakedGlyph* glyph = font.glyph(character);
            // A letter's picture sits at a whole-pixel position, so one atlas pixel lands on exactly one screen pixel.
            if (glyph != nullptr && glyph->x1 > glyph->x0 && glyph->y1 > glyph->y0) {
                atlasQuad(std::round(pen + glyph->xOffset), std::round(lineTop + font.ascent()) + std::round(glyph->yOffset), *glyph, sheet, color);
            }
            pen += glyph != nullptr ? glyph->advance : font.advance();
        }
    }

    std::string formatBytes(uint64_t bytes)
    {
        constexpr double kilo = 1024.0;
        const auto value = static_cast<double>(bytes);
        if (value < kilo) return std::format("{} B", bytes);
        if (value < kilo * kilo) return std::format("{:.1f} KB", value / kilo);
        if (value < kilo * kilo * kilo) return std::format("{:.1f} MB", value / (kilo * kilo));
        return std::format("{:.2f} GB", value / (kilo * kilo * kilo));
    }

    std::string formatCount(uint64_t count)
    {
        constexpr uint64_t thousand = 1'000;
        constexpr uint64_t million = 1'000'000;
        if (count < thousand) return std::format("{}", count);
        if (count < million) return std::format("{:.1f}K", static_cast<double>(count) / static_cast<double>(thousand));
        return std::format("{:.1f}M", static_cast<double>(count) / static_cast<double>(million));
    }

    std::vector<std::string> overlayLines(const EngineStats& stats, const OverlayInfo& info)
    {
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
        return lines;
    }

    int overlayFontHeight(float contentScale, float overlayScale)
    {
        constexpr float defaultPoints = 12.0f;
        const float scale = (std::isnan(contentScale) || contentScale <= 0.0f ? 1.0f : contentScale) * (std::isnan(overlayScale) || overlayScale <= 0.0f ? 1.0f : overlayScale);
        const int height = std::clamp(static_cast<int>(std::lround(defaultPoints * scale)), 8, 128);
        return height;
    }

    void buildOverlay(OverlayBuilder& builder, const StatsCollector& collector, const OverlayInfo& info, const GlyphSheet& sheet)
    {
        const OverlayFont& font = *sheet.font;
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
        builder.rect(margin, margin, panelWidth, panelHeight, {0, 0, 0, 170}, sheet);

        const float textLeft = margin + padding;
        float y = margin + padding;
        const OverlayColor textColor{235, 235, 235, 255};

        for (size_t i = 0; i < lines.size(); ++i) {
            builder.text(textLeft, y, sheet, lines[i], textColor);
            y += lineHeight;

            if (i + 1 == overlayGraphAfter) { // the frame-time graph, between the two groups of lines
                const float graphBottom = y + graphHeight;
                constexpr double fullScaleMs = 34.0; // the graph shows 0 to 34 milliseconds, and a bar is cut off there
                const auto barHeight = [&](double ms) {
                    return static_cast<float>(std::min(ms, fullScaleMs) / fullScaleMs) * graphHeight;
                };
                // A thin line at 60 FPS (16.7 ms), so it is easy to see which frames made it.
                builder.rect(textLeft, graphBottom - barHeight(targetFrameMilliseconds), graphWidth, 1.0f, {120, 120, 120, 200}, sheet);
                for (size_t bar = 0; bar < collector.historyCount(); ++bar) {
                    const double ms = collector.historyAt(bar);
                    const float height = std::max(barHeight(ms), 1.0f);
                    builder.rect(textLeft + static_cast<float>(bar) * barWidth, graphBottom - height, barWidth, height, frameTimeColor(ms), sheet);
                }
                y = graphBottom + lineHeight * 0.25f;
            }
        }

        // The controls, set apart from the numbers and in another colour.
        y += lineHeight * 0.5f;
        for (const std::string& line : info.controls) {
            builder.text(textLeft, y, sheet, line, {150, 190, 230, 255});
            y += lineHeight;
        }
    }

} // Lens::Internal
