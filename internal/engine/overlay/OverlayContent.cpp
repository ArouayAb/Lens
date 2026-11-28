#include "engine/overlay/OverlayContent.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <cmath>
#include "engine/fonts/OverlayFont.hpp"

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

        // How many scopes of a frame the scopes page lists, and how deep: the rest is in the saved trace.
        constexpr size_t maxScopeLines = 18;
        constexpr uint32_t maxScopeDepth = 2;
        constexpr double smallestScopeMilliseconds = 0.01;

        std::string scopeText(const ProfileScopeRecord& scope)
        {
            const std::string allocations = scope.allocations > 0 ? std::format(" | {} allocs", scope.allocations) : std::string();
            return std::format("{}{} {:.2f} ms{}", std::string(scope.depth * 2, ' '), scope.name, scope.durationMs, allocations);
        }

        std::vector<OverlayLine> scopeLines(const Profiler* profiler, const EngineStats& stats)
        {
            std::vector<OverlayLine> lines;
            if (profiler == nullptr || !profiler->enabled()) {
                lines.push_back({"the profiler is off", -1.0f});
                lines.push_back({"set developer.profiler to see the scopes", -1.0f});
                return lines;
            }
            // The bars are drawn against the frame: the longest scope of the frame fills the width, unless the frame took longer than that.
            double longest = 0.0;
            for (size_t i = 0; i < profiler->scopeCount(); ++i) longest = std::max(longest, profiler->scopes()[i].durationMs);
            const double full = std::max(longest, 0.001);
            lines.push_back({std::format("scopes of the last frame ({} of them)", profiler->scopeCount()), -1.0f});
            size_t shown = 0, left = 0;
            for (size_t i = 0; i < profiler->scopeCount(); ++i) {
                const ProfileScopeRecord& scope = profiler->scopes()[i];
                if (scope.depth > maxScopeDepth || scope.durationMs < smallestScopeMilliseconds) continue;
                if (shown == maxScopeLines) {
                    ++left;
                    continue;
                }
                lines.push_back({scopeText(scope), static_cast<float>(scope.durationMs / full)});
                ++shown;
            }
            if (left > 0) lines.push_back({std::format("... {} more", left), -1.0f});

            std::string hitches = std::format("hitches {} (over {:.1f} ms)", profiler->hitchCount(), profiler->hitchThresholdMs());
            if (profiler->hitchCount() > 0) {
                const HitchCapture& last = profiler->hitchAt(profiler->hitchCount() - 1);
                hitches += std::format(" | last: frame {}, {:.1f} ms", last.frame, last.frameMs);
            }
            lines.push_back({std::move(hitches), -1.0f});
            static_cast<void>(stats);
            return lines;
        }

        std::vector<OverlayLine> gpuLines(const EngineStats& stats)
        {
            std::vector<OverlayLine> lines;
            if (stats.gpuPassCount == 0) {
                lines.push_back({"this GPU cannot time the passes", -1.0f});
            } else {
                // The first is all of the frame, the others are parts of it: the bars are shares of the frame.
                const double frame = std::max(stats.gpuPasses[0].milliseconds, 0.001);
                for (uint32_t i = 0; i < stats.gpuPassCount; ++i) {
                    lines.push_back({std::format("{}{} {:.2f} ms", i == 0 ? "" : "  ", stats.gpuPasses[i].name, stats.gpuPasses[i].milliseconds),
                                     static_cast<float>(std::min(stats.gpuPasses[i].milliseconds / frame, 1.0))});
                }
            }
            lines.push_back({"passes: draws | triangles | entities drawn of seen", -1.0f});
            for (uint32_t i = 0; i < stats.passCount; ++i) {
                const PassStats& pass = stats.passes[i];
                lines.push_back({std::format("  {} {} | {} | {} of {}", pass.name, pass.drawCalls, formatCount(pass.triangles), pass.entitiesDrawn, pass.entitiesSeen), -1.0f});
            }
            return lines;
        }

        // How many topics the topics page lists: the rest is counted.
        constexpr size_t maxTopicLines = 24;

        // A figure with its unit: bytes and times as people read them, anything else as it is.
        // The largest number that converts to a byte count (a double has no such bound, and NaN is none).
        constexpr double largestByteCount = 1.8e19;

        std::string topicValueText(double value, const std::string& unit)
        {
            if (unit == unitBytes) return formatBytes(static_cast<uint64_t>(std::isnan(value) ? 0.0 : std::clamp(value, 0.0, largestByteCount)));
            if (unit == unitMilliseconds) return std::format("{:.3f} {}", value, unit);
            return unit.empty() ? std::format("{:.6g}", value) : std::format("{:.6g} {}", value, unit);
        }

        std::vector<OverlayLine> topicLines(const OverlaySink* sink)
        {
            std::vector<OverlayLine> lines;
            if (sink == nullptr) {
                lines.push_back({"the topics are not being read", -1.0f});
                return lines;
            }
            const TopicRegistry& registry = sink->registry();
            size_t seen = 0;
            for (size_t i = 0; i < registry.size(); ++i) seen += sink->sampleOf(registry.at(i).id()).seen ? 1 : 0;
            if (seen == 0) {
                lines.push_back({std::format("{} topics, none seen yet (the next frame)", registry.size()), -1.0f});
                return lines;
            }
            lines.push_back({std::format("topics seen {} of {}", seen, registry.size()), -1.0f});
            size_t shown = 0;
            for (size_t i = 0; i < registry.size(); ++i) {
                const Topic& topic = registry.at(i);
                const TopicSample& sample = sink->sampleOf(topic.id());
                if (!sample.seen) continue;
                if (shown == maxTopicLines) break;
                lines.push_back({std::format("{} {}", topic.label(), topicValueText(sample.value, topic.unit())), -1.0f});
                ++shown;
            }
            if (seen > shown) lines.push_back({std::format("... {} more", seen - shown), -1.0f});
            return lines;
        }

        std::vector<OverlayLine> physicsLines(const EngineStats& stats)
        {
            const PhysicsStats& physics = stats.physics;
            std::vector<OverlayLine> lines;
            lines.push_back({std::format("bodies {} | awake {} | asleep {}", physics.bodies, physics.awakeBodies, physics.bodies - std::min(physics.awakeBodies, physics.bodies)), -1.0f});
            lines.push_back({std::format("steps this frame {} | {:.2f} ms", physics.steps, physics.stepMs), -1.0f});
            lines.push_back({std::format("threads {}", physics.threads), -1.0f});
            return lines;
        }

    } // namespace

    const char* overlayPageName(OverlayPage page)
    {
        switch (page) {
            case OverlayPage::Frame: return "frame";
            case OverlayPage::Scopes: return "scopes";
            case OverlayPage::Gpu: return "gpu and passes";
            case OverlayPage::Physics: return "physics";
            case OverlayPage::Topics: return "topics";
        }
        return "frame";
    }

    OverlayPage nextOverlayPage(OverlayPage page)
    {
        return static_cast<OverlayPage>((static_cast<size_t>(page) + 1) % overlayPageCount);
    }

    std::vector<OverlayLine> overlayPageLines(OverlayPage page, const EngineStats& stats, const OverlayView& view)
    {
        switch (page) {
            case OverlayPage::Frame: break;
            case OverlayPage::Scopes: return scopeLines(view.profiler, stats);
            case OverlayPage::Gpu: return gpuLines(stats);
            case OverlayPage::Physics: return physicsLines(stats);
            case OverlayPage::Topics: return topicLines(view.topics);
        }
        return {};
    }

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
        if (stats.allocations.counted) lines.push_back(std::format("allocs {} | {} a frame", stats.allocations.allocations, formatBytes(stats.allocations.bytes)));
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

    void buildOverlay(OverlayBuilder& builder, const StatsCollector& collector, const OverlayInfo& info, const GlyphSheet& sheet, const OverlayView& view)
    {
        const OverlayFont& font = *sheet.font;
        // The top of the panel is the same on every page; under the graph comes the page's own part.
        std::vector<OverlayLine> lines;
        const std::vector<std::string> frameLines = overlayLines(collector.stats(), info);
        for (size_t i = 0; i < frameLines.size() && i < overlayGraphAfter; ++i) lines.push_back({frameLines[i], -1.0f});
        if (view.pageLine) {
            lines.push_back({std::format("page {}/{}: {}", static_cast<size_t>(view.page) + 1, overlayPageCount, overlayPageName(view.page)), -1.0f});
        }
        if (view.page == OverlayPage::Frame) {
            for (size_t i = overlayGraphAfter; i < frameLines.size(); ++i) lines.push_back({frameLines[i], -1.0f});
        } else {
            for (OverlayLine& line : overlayPageLines(view.page, collector.stats(), view)) lines.push_back(std::move(line));
        }
        const float lineHeight = font.lineHeight();
        const float padding = std::round(lineHeight * 0.5f);
        const float margin = std::round(lineHeight * 0.5f);

        // The panel is as wide as the widest line; the graph spans the same width.
        float widest = 0.0f;
        for (const OverlayLine& line : lines) widest = std::max(widest, font.textWidth(line.text));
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

        // Frames the profiler calls hitches are marked on the graph.
        const double hitchMs = view.profiler != nullptr && view.profiler->enabled() ? view.profiler->hitchThresholdMs() : 0.0;

        for (size_t i = 0; i < lines.size(); ++i) {
            if (lines[i].bar >= 0.0f) {
                const float width = std::max(1.0f, std::min(lines[i].bar, 1.0f) * contentWidth);
                builder.rect(textLeft, y, width, std::max(1.0f, lineHeight - 2.0f), {60, 110, 160, 160}, sheet);
            }
            builder.text(textLeft, y, sheet, lines[i].text, textColor);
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
                    if (hitchMs > 0.0 && ms > hitchMs) builder.rect(textLeft + static_cast<float>(bar) * barWidth, graphBottom - graphHeight, barWidth, 2.0f, {255, 255, 255, 255}, sheet);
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
