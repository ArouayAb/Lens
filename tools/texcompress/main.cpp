// lens_texcompress: turns pictures into compressed textures (ASTC blocks in a KTX2 file) next to them, so that the engine loads them without decoding and keeps them a quarter to an eighth
// of the size in GPU memory. `wall_diff_2k.jpg` becomes `wall_diff_2k.ktx2`; the engine uses the .ktx2 whenever it is next to the picture it was asked for (docs/assets.md).
//
//   lens_texcompress [options] FILE_OR_FOLDER...
//     --block-colour 4x4|6x6   the blocks of colour pictures (default 6x6: 0.44 bytes a pixel)
//     --block-data 4x4|6x6     the blocks of normals, roughness and the like (default 4x4: 1 byte a pixel)
//     --quality fast|medium|thorough   how hard the encoder looks (default medium)
//     --force                  make the copy even when it is newer than the picture
//     --jobs N                 pictures compressed at the same time (default: the cores)
//
// Which pictures are colour (read as sRGB, averaged in linear light when the smaller levels are made) and which are data is told by the name: `diff`, `albedo`, `color`, `colour`, `basecolor`
// are colour; everything else is data. A normal map (`nor`, `normal`) is averaged as vectors and renormalised.
#include <astcenc.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "platform/files/ImageIO.hpp"
#include "platform/files/Ktx2.hpp"

namespace fs = std::filesystem;
using namespace Lens;

namespace {

    struct Settings {
        unsigned colourBlock{6};
        unsigned dataBlock{4};
        float quality{ASTCENC_PRE_MEDIUM};
        bool force{false};
        unsigned jobs{0};
    };

    enum class Kind { Colour, Data, Normal };

    bool contains(const std::string& text, const char* word)
    {
        return text.find(word) != std::string::npos;
    }

    Kind kindOf(const fs::path& picture)
    {
        std::string name = picture.stem().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (contains(name, "normal") || contains(name, "_nor") || contains(name, "_nrm")) return Kind::Normal;
        if (contains(name, "diff") || contains(name, "albedo") || contains(name, "colour") || contains(name, "color")) return Kind::Colour;
        return Kind::Data;
    }

    float srgbToLinear(float c)
    {
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

    float linearToSrgb(float c)
    {
        return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    }

    // The next level: every pixel is the mean of the four it covers (an odd edge repeats its last pixel). Colour is averaged in linear light, a normal as a vector, data as it is.
    ImageData halve(const ImageData& in, Kind kind)
    {
        ImageData out;
        out.width = std::max(in.width / 2, 1u);
        out.height = std::max(in.height / 2, 1u);
        out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
        static const std::vector<float> toLinear = [] {
            std::vector<float> table(256);
            for (int i = 0; i < 256; ++i) table[static_cast<size_t>(i)] = srgbToLinear(static_cast<float>(i) / 255.0f);
            return table;
        }();
        for (uint32_t y = 0; y < out.height; ++y) {
            for (uint32_t x = 0; x < out.width; ++x) {
                const uint32_t x0 = std::min(x * 2, in.width - 1), x1 = std::min(x * 2 + 1, in.width - 1);
                const uint32_t y0 = std::min(y * 2, in.height - 1), y1 = std::min(y * 2 + 1, in.height - 1);
                const uint8_t* p[4] = {&in.pixels[(static_cast<size_t>(y0) * in.width + x0) * 4], &in.pixels[(static_cast<size_t>(y0) * in.width + x1) * 4],
                                       &in.pixels[(static_cast<size_t>(y1) * in.width + x0) * 4], &in.pixels[(static_cast<size_t>(y1) * in.width + x1) * 4]};
                uint8_t* o = &out.pixels[(static_cast<size_t>(y) * out.width + x) * 4];
                if (kind == Kind::Normal) {
                    float v[3] = {0, 0, 0};
                    for (const uint8_t* q : p)
                        for (int c = 0; c < 3; ++c) v[c] += static_cast<float>(q[c]) / 127.5f - 1.0f;
                    const float length = std::max(std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), 1e-6f);
                    for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>(std::clamp(std::lround((v[c] / length * 0.5f + 0.5f) * 255.0f), 0l, 255l));
                } else {
                    for (int c = 0; c < 3; ++c) {
                        if (kind == Kind::Colour) {
                            const float mean = (toLinear[p[0][c]] + toLinear[p[1][c]] + toLinear[p[2][c]] + toLinear[p[3][c]]) * 0.25f;
                            o[c] = static_cast<uint8_t>(std::clamp(std::lround(linearToSrgb(mean) * 255.0f), 0l, 255l));
                        } else {
                            o[c] = static_cast<uint8_t>((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) / 4);
                        }
                    }
                }
                o[3] = static_cast<uint8_t>((p[0][3] + p[1][3] + p[2][3] + p[3][3] + 2) / 4);
            }
        }
        return out;
    }

    // One level into blocks.
    std::vector<uint8_t> encode(astcenc_context* context, const ImageData& level, unsigned block)
    {
        const unsigned across = (level.width + block - 1) / block;
        const unsigned down = (level.height + block - 1) / block;
        std::vector<uint8_t> out(static_cast<size_t>(across) * down * 16);
        astcenc_image image{};
        image.dim_x = level.width;
        image.dim_y = level.height;
        image.dim_z = 1;
        image.data_type = ASTCENC_TYPE_U8;
        void* slice = const_cast<uint8_t*>(level.pixels.data());
        image.data = &slice;
        const astcenc_swizzle swizzle{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
        astcenc_compress_reset(context);
        const astcenc_error error = astcenc_compress_image(context, &image, &swizzle, out.data(), out.size(), 0);
        if (error != ASTCENC_SUCCESS) throw std::runtime_error(std::string("astcenc: ") + astcenc_get_error_string(error));
        return out;
    }

    Rhi::Format formatFor(unsigned block, bool srgb)
    {
        if (block == 4) return srgb ? Rhi::Format::Astc4x4Srgb : Rhi::Format::Astc4x4Unorm;
        return srgb ? Rhi::Format::Astc6x6Srgb : Rhi::Format::Astc6x6Unorm;
    }

    struct Totals {
        std::atomic<uint64_t> pictures{0}, skipped{0}, failed{0}, before{0}, after{0};
        std::mutex output;
    };

    void compress(const fs::path& picture, const Settings& settings, Totals& totals)
    {
        const fs::path target = fs::path(picture).replace_extension(".ktx2");
        std::error_code ignored;
        if (!settings.force && fs::exists(target, ignored) && fs::last_write_time(target, ignored) >= fs::last_write_time(picture, ignored)) {
            ++totals.skipped;
            return;
        }
        try {
            const Kind kind = kindOf(picture);
            const unsigned block = kind == Kind::Colour ? settings.colourBlock : settings.dataBlock;
            const bool srgb = kind == Kind::Colour;
            ImageData level = loadImage(picture);
            const uint64_t rgbaBytes = static_cast<uint64_t>(level.width) * level.height * 4 * 4 / 3; // with its mips
            astcenc_config config;
            astcenc_error error = astcenc_config_init(srgb ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, block, block, 1, settings.quality, 0, &config);
            if (error != ASTCENC_SUCCESS) throw std::runtime_error(std::string("astcenc: ") + astcenc_get_error_string(error));
            astcenc_context* context = nullptr;
            error = astcenc_context_alloc(&config, 1, &context, nullptr);
            if (error != ASTCENC_SUCCESS) throw std::runtime_error(std::string("astcenc: ") + astcenc_get_error_string(error));

            CompressedImage result;
            result.format = formatFor(block, srgb);
            result.width = level.width;
            result.height = level.height;
            try {
                for (;;) {
                    const std::vector<uint8_t> blocks = encode(context, level, block);
                    result.levels.push_back(blocks.size());
                    result.data.insert(result.data.end(), blocks.begin(), blocks.end());
                    if (level.width == 1 && level.height == 1) break;
                    level = halve(level, kind);
                }
            } catch (...) {
                astcenc_context_free(context);
                throw;
            }
            astcenc_context_free(context);

            const std::vector<uint8_t> file = writeKtx2(result);
            const fs::path partial = fs::path(target).concat(".partial"); // written whole, then renamed: a crash never leaves half a file that the engine would find
            {
                std::ofstream out(partial, std::ios::binary);
                out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
                if (!out) throw std::runtime_error("cannot write " + partial.string());
            }
            fs::rename(partial, target);
            totals.before += rgbaBytes;
            totals.after += result.data.size();
            ++totals.pictures;
        } catch (const std::exception& problem) {
            ++totals.failed;
            std::lock_guard lock(totals.output);
            std::cerr << "lens_texcompress: " << picture.string() << ": " << problem.what() << "\n";
        }
    }

    bool isPicture(const fs::path& path)
    {
        std::string extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return extension == ".jpg" || extension == ".jpeg" || extension == ".png";
    }

    bool parseBlock(const std::string& text, unsigned& block)
    {
        if (text == "4x4") block = 4;
        else if (text == "6x6") block = 6;
        else return false;
        return true;
    }

} // namespace

int main(int argc, char** argv)
{
    Settings settings;
    std::vector<fs::path> roots;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "lens_texcompress: " << argument << " needs a value\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (argument == "--block-colour") {
            if (!parseBlock(value(), settings.colourBlock)) { std::cerr << "lens_texcompress: --block-colour is 4x4 or 6x6\n"; return 2; }
        } else if (argument == "--block-data") {
            if (!parseBlock(value(), settings.dataBlock)) { std::cerr << "lens_texcompress: --block-data is 4x4 or 6x6\n"; return 2; }
        } else if (argument == "--quality") {
            const std::string q = value();
            if (q == "fast") settings.quality = ASTCENC_PRE_FAST;
            else if (q == "medium") settings.quality = ASTCENC_PRE_MEDIUM;
            else if (q == "thorough") settings.quality = ASTCENC_PRE_THOROUGH;
            else { std::cerr << "lens_texcompress: --quality is fast, medium or thorough\n"; return 2; }
        } else if (argument == "--force") {
            settings.force = true;
        } else if (argument == "--jobs") {
            settings.jobs = static_cast<unsigned>(std::max(1, std::atoi(value().c_str())));
        } else if (argument == "--help" || argument == "-h") {
            std::cout << "lens_texcompress [--block-colour 4x4|6x6] [--block-data 4x4|6x6] [--quality fast|medium|thorough] [--force] [--jobs N] FILE_OR_FOLDER...\n";
            return 0;
        } else if (!argument.empty() && argument[0] == '-') {
            std::cerr << "lens_texcompress: unknown option " << argument << " (see --help)\n";
            return 2;
        } else {
            roots.emplace_back(argument);
        }
    }
    if (roots.empty()) {
        std::cerr << "lens_texcompress: nothing to do (give files or folders; see --help)\n";
        return 2;
    }

    std::vector<fs::path> pictures;
    for (const fs::path& root : roots) {
        std::error_code error;
        if (fs::is_directory(root, error)) {
            for (const auto& entry : fs::recursive_directory_iterator(root, error)) {
                if (entry.is_regular_file() && isPicture(entry.path())) pictures.push_back(entry.path());
            }
        } else if (fs::is_regular_file(root, error) && isPicture(root)) {
            pictures.push_back(root);
        } else {
            std::cerr << "lens_texcompress: " << root.string() << " is not a picture or a folder\n";
            return 2;
        }
    }
    std::sort(pictures.begin(), pictures.end());

    Totals totals;
    std::atomic<size_t> next{0};
    const unsigned jobs = std::max(1u, settings.jobs != 0 ? settings.jobs : std::thread::hardware_concurrency());
    std::vector<std::thread> workers;
    for (unsigned j = 0; j < jobs; ++j) {
        workers.emplace_back([&] {
            for (size_t i = next++; i < pictures.size(); i = next++) {
                compress(pictures[i], settings, totals);
                if ((i + 1) % 25 == 0) {
                    std::lock_guard lock(totals.output);
                    std::cout << "  " << (i + 1) << " of " << pictures.size() << "\n" << std::flush;
                }
            }
        });
    }
    for (std::thread& worker : workers) worker.join();

    const double mb = 1.0 / (1024.0 * 1024.0);
    std::printf("%llu pictures compressed, %llu left as they were (up to date), %llu failed\n", static_cast<unsigned long long>(totals.pictures.load()),
                static_cast<unsigned long long>(totals.skipped.load()), static_cast<unsigned long long>(totals.failed.load()));
    if (totals.pictures > 0) {
        std::printf("GPU memory of what was compressed: %.0f MB as pixels, %.0f MB as blocks (%.1f times less)\n", static_cast<double>(totals.before.load()) * mb,
                    static_cast<double>(totals.after.load()) * mb, static_cast<double>(totals.before.load()) / static_cast<double>(std::max<uint64_t>(totals.after.load(), 1)));
    }
    return totals.failed > 0 ? 1 : 0;
}
