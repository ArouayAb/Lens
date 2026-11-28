#include "engine/geometry/MeshLodFile.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        constexpr char magic[4] = {'L', 'N', 'L', 'D'};
        constexpr uint32_t version = 1;

        void put32(std::vector<uint8_t>& out, uint32_t value)
        {
            const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
            out.insert(out.end(), bytes, bytes + 4);
        }

        class Reader {
        public:
            explicit Reader(std::span<const uint8_t> bytes) : bytes_(bytes) {}
            uint32_t u32()
            {
                need(4);
                uint32_t value;
                std::memcpy(&value, bytes_.data() + at_, 4);
                at_ += 4;
                return value;
            }
            float f32()
            {
                const uint32_t bits = u32();
                float value;
                std::memcpy(&value, &bits, 4);
                return value;
            }
            // A list of `count` numbers, checked against what is left before anything is made (a damaged count must not ask for gigabytes).
            std::vector<uint32_t> u32s(size_t count)
            {
                if (count > (bytes_.size() - at_) / 4) throw std::runtime_error("mesh levels: the file is cut short");
                std::vector<uint32_t> values(count);
                std::memcpy(values.data(), bytes_.data() + at_, count * 4);
                at_ += count * 4;
                return values;
            }
            [[nodiscard]] bool atEnd() const { return at_ == bytes_.size(); }

        private:
            void need(size_t count) const
            {
                if (bytes_.size() - at_ < count) throw std::runtime_error("mesh levels: the file is cut short");
            }
            std::span<const uint8_t> bytes_;
            size_t at_{0};
        };

    } // namespace

    std::filesystem::path meshLodPath(const std::filesystem::path& model)
    {
        std::filesystem::path path = model;
        path.replace_extension(".lods");
        return path;
    }

    std::vector<uint8_t> writeMeshLods(const std::vector<MeshLodSet>& sets)
    {
        std::vector<uint8_t> out(magic, magic + 4);
        put32(out, version);
        put32(out, static_cast<uint32_t>(sets.size()));
        for (const MeshLodSet& set : sets) {
            put32(out, set.vertexCount);
            put32(out, set.indexCount);
            put32(out, static_cast<uint32_t>(set.lods.size()));
            for (const MeshLod& lod : set.lods) {
                uint32_t bits;
                std::memcpy(&bits, &lod.error, 4);
                put32(out, bits);
                put32(out, static_cast<uint32_t>(lod.indices.size()));
                const auto* bytes = reinterpret_cast<const uint8_t*>(lod.indices.data());
                out.insert(out.end(), bytes, bytes + lod.indices.size() * 4);
            }
        }
        return out;
    }

    std::vector<MeshLodSet> parseMeshLods(std::span<const uint8_t> bytes)
    {
        if (bytes.size() < 12 || std::memcmp(bytes.data(), magic, 4) != 0) throw std::runtime_error("mesh levels: not a file of mesh levels");
        Reader in(bytes.subspan(4));
        if (in.u32() != version) throw std::runtime_error("mesh levels: a version of the file this engine does not read");
        const uint32_t meshCount = in.u32();
        std::vector<MeshLodSet> sets;
        for (uint32_t m = 0; m < meshCount; ++m) {
            MeshLodSet set;
            set.vertexCount = in.u32();
            set.indexCount = in.u32();
            const uint32_t lodCount = in.u32();
            size_t previous = set.indexCount;
            float previousError = 0.0f;
            for (uint32_t l = 0; l < lodCount; ++l) {
                MeshLod lod;
                lod.error = in.f32();
                const uint32_t count = in.u32();
                lod.indices = in.u32s(count);
                if (count == 0 || count % 3 != 0) throw std::runtime_error("mesh levels: a level is not made of whole triangles");
                for (const uint32_t index : lod.indices) {
                    if (index >= set.vertexCount) throw std::runtime_error("mesh levels: a level has an index past the vertices of its mesh");
                }
                if (count >= previous || !(lod.error > previousError)) throw std::runtime_error("mesh levels: the levels do not get coarser");
                previous = count;
                previousError = lod.error;
                set.lods.push_back(std::move(lod));
            }
            sets.push_back(std::move(set));
        }
        if (!in.atEnd()) throw std::runtime_error("mesh levels: bytes after the last mesh");
        return sets;
    }

    std::vector<MeshLodSet> loadMeshLods(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("Failed to open " + path.string());
        const std::streamsize size = file.tellg();
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(bytes.data()), size);
        if (!file) throw std::runtime_error("Failed to read " + path.string());
        try {
            return parseMeshLods(bytes);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(path.string() + ": " + error.what());
        }
    }

    size_t attachMeshLods(std::vector<MeshData>& meshes, const std::filesystem::path& model)
    {
        const std::filesystem::path path = meshLodPath(model);
        std::error_code ignored;
        if (!std::filesystem::is_regular_file(path, ignored)) return 0;
        try {
            std::vector<MeshLodSet> sets = loadMeshLods(path);
            if (sets.size() != meshes.size()) throw std::runtime_error("it was made for a model of " + std::to_string(sets.size()) + " meshes, this one has " + std::to_string(meshes.size()));
            for (size_t i = 0; i < sets.size(); ++i) {
                if (sets[i].vertexCount != meshes[i].vertices.size() || sets[i].indexCount != meshes[i].indices.size()) {
                    throw std::runtime_error("mesh " + std::to_string(i) + " is not the one the levels were made for (the model was changed: run lens_meshlod again)");
                }
            }
            size_t made = 0;
            for (size_t i = 0; i < sets.size(); ++i) {
                if (sets[i].lods.empty()) continue;
                meshes[i].lods = std::move(sets[i].lods);
                ++made;
            }
            return made;
        } catch (const std::exception& problem) {
            LENS_LOG(warn, "The mesh levels beside {} are not used: {}", model.string(), problem.what());
            return 0;
        }
    }

} // Lens::Internal
