#include "Results.hpp"

#include <cstdio>

namespace Bench {

    namespace {

        std::string quote(const std::string& text)
        {
            std::string out = "\"";
            for (const char c : text) {
                switch (c) {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (static_cast<unsigned char>(c) < 0x20) {
                            char escape[8];
                            std::snprintf(escape, sizeof(escape), "\\u%04x", static_cast<unsigned>(c));
                            out += escape;
                        } else {
                            out += c;
                        }
                }
            }
            return out + "\"";
        }

        std::string number(double value, int decimals = 3)
        {
            char text[64];
            std::snprintf(text, sizeof(text), "%.*f", decimals, value);
            return text;
        }

    } // namespace

    std::string toJson(const RunInfo& run, const std::vector<SceneResult>& scenes)
    {
        std::string out = "{\n";
        out += "  \"engineVersion\": " + quote(run.engineVersion) + ",\n";
        out += "  \"gpu\": " + quote(run.gpu) + ",\n  \"backend\": " + quote(run.backend) + ",\n";
        out += "  \"preset\": " + quote(run.preset) + ",\n  \"windowMode\": " + quote(run.windowMode) + ",\n  \"resolution\": " + quote(run.resolution) + ",\n";
        out += "  \"pixels\": [" + std::to_string(run.pixelsWide) + ", " + std::to_string(run.pixelsHigh) + "],\n";
        out += "  \"threads\": " + std::to_string(run.threads) + ",\n";
        out += std::string("  \"quick\": ") + (run.quick ? "true" : "false") + ",\n";
        out += "  \"score\": " + (run.quick ? std::string("null") : number(run.overall, 0)) + ",\n";
        out += "  \"scenes\": [";
        for (size_t i = 0; i < scenes.size(); ++i) {
            const SceneResult& s = scenes[i];
            out += i == 0 ? "\n" : ",\n";
            out += "    {\"name\": " + quote(s.name) + ", \"loadScale\": " + number(static_cast<double>(s.loadScale), 2) + ", \"metric\": " + quote(s.metric) + ", \"measured\": " + number(s.measured) + ", \"reference\": " + number(s.reference) +
                   ", \"score\": " + (run.quick || s.reference <= 0.0 || s.loadScale != 1.0f ? std::string("null") : number(s.score, 0)) + ", \"weight\": " + number(s.weight, 2) + ",\n";
            out += "     \"frames\": " + std::to_string(s.frames) + ", \"seconds\": " + number(s.seconds, 2) + ", \"averageFrameMs\": " + number(s.averageFrameMs) +
                   ", \"onePercentLowFps\": " + number(s.onePercentLowFps, 1) + ", \"averageGpuMs\": " + number(s.averageGpuMs) + ", \"averagePhysicsStepMs\": " + number(s.averagePhysicsStepMs) + ",\n";
            out += "     \"peakBodies\": " + std::to_string(s.peakBodies) + ", \"drawCalls\": " + std::to_string(s.drawCalls) + ", \"triangles\": " + std::to_string(s.triangles) +
                   ", \"peakMemoryBytes\": " + std::to_string(s.peakMemoryBytes) + ",\n     \"peakGpuBytes\": " + std::to_string(s.peakGpuBytes) + ", \"peakTextureBytes\": " + std::to_string(s.peakTextureBytes) +
                   ", \"peakMeshBytes\": " + std::to_string(s.peakMeshBytes) + ", \"buildSeconds\": " + number(s.buildSeconds, 2) + "}";
        }
        out += scenes.empty() ? "]\n}\n" : "\n  ]\n}\n";
        return out;
    }

    std::string toTable(const RunInfo& run, const std::vector<SceneResult>& scenes)
    {
        std::string out;
        char line[256];
        std::snprintf(line, sizeof(line), "Lens benchmark   %s   %s %dx%d (%s)   preset %s   %u threads%s\n", run.gpu.c_str(), run.resolution.c_str(), run.pixelsWide, run.pixelsHigh, run.windowMode.c_str(),
                      run.preset.c_str(), run.threads, run.quick ? "   QUICK RUN: no score" : "");
        out += line;
        out += "------------------------------------------------------------------------------------------------\n";
        std::snprintf(line, sizeof(line), "%-14s %7s %9s %9s %9s %9s %8s %10s\n", "scene", "frames", "frame ms", "gpu ms", "step ms", "1% low", "metric", "score");
        out += line;
        for (const SceneResult& s : scenes) {
            char score[32] = "-";
            if (!run.quick && s.reference > 0.0 && s.loadScale == 1.0f) std::snprintf(score, sizeof(score), "%.0f", s.score);
            char name[48];
            if (s.loadScale == 1.0f) std::snprintf(name, sizeof(name), "%s", s.name.c_str());
            else std::snprintf(name, sizeof(name), "%s x%.1f", s.name.c_str(), static_cast<double>(s.loadScale));
            std::snprintf(line, sizeof(line), "%-14s %7u %9.2f %9.2f %9.3f %7.0f/s %8.3f %10s\n", name, s.frames, s.averageFrameMs, s.averageGpuMs, s.averagePhysicsStepMs, s.onePercentLowFps, s.measured, score);
            out += line;
        }
        out += "------------------------------------------------------------------------------------------------\n";
        if (!run.quick && run.overall > 0.0) {
            std::snprintf(line, sizeof(line), "Overall score: %.0f\n", run.overall);
            out += line;
        }
        return out;
    }

} // Bench
