#pragma once

// Writes small glTF files for tests of the importer: a folder of its own, a buffer inside the file, and as many triangles
// and materials as a test needs. Everything the importer reads can be set through the fields.

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

namespace LensTest {

    inline std::string base64Encode(const std::vector<uint8_t>& bytes)
    {
        static const char* const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        for (size_t i = 0; i < bytes.size(); i += 3) {
            const uint32_t chunk = (static_cast<uint32_t>(bytes[i]) << 16) |
                                   (i + 1 < bytes.size() ? static_cast<uint32_t>(bytes[i + 1]) << 8 : 0u) |
                                   (i + 2 < bytes.size() ? static_cast<uint32_t>(bytes[i + 2]) : 0u);
            out += alphabet[(chunk >> 18) & 63];
            out += alphabet[(chunk >> 12) & 63];
            out += i + 1 < bytes.size() ? alphabet[(chunk >> 6) & 63] : '=';
            out += i + 2 < bytes.size() ? alphabet[chunk & 63] : '=';
        }
        return out;
    }

    struct GltfBuilder {
        std::string name = "model";
        bool withNormals = true;
        bool withUvs = true;
        bool indexed = false;
        int primitiveMode = 4;                   // 4: triangles, 1: lines
        bool omitPosition = false;               // a primitive with no positions
        std::string materials = "[]";            // the JSON array of materials
        std::string textures = "[]";             // the JSON array of textures
        std::string images = "[]";               // the JSON array of images
        std::string samplers = "[]";             // the JSON array of samplers
        int material = -1;                       // the material index of the primitive, or -1 for none
        int nodeCount = 1;                       // that many nodes, all using the same mesh
        bool nested = false;                     // node k is the child of node k - 1 (one chain), and only node 0 is in the scene
        bool reversed = false;                   // with nested: the file lists the nodes the other way round, so a child comes before its parent

        // Returns the path of the file, in a folder of its own that the caller may fill with images.
        [[nodiscard]] std::filesystem::path write() const
        {
            const std::filesystem::path directory = std::filesystem::temp_directory_path() / ("lens_gltf_" + name);
            std::filesystem::create_directories(directory);

            std::vector<uint8_t> bytes;
            const auto addFloats = [&](std::initializer_list<float> values) {
                for (const float value : values) {
                    uint8_t raw[4];
                    std::memcpy(raw, &value, 4);
                    bytes.insert(bytes.end(), raw, raw + 4);
                }
            };
            addFloats({0, 0, 0, 1, 0, 0, 0, 1, 0});   // positions, 36 bytes from 0
            addFloats({0, 0, 1, 0, 0, 1, 0, 0, 1});   // normals, from 36
            addFloats({0, 1, 1, 1, 0, 0});            // uvs, from 72
            for (const uint16_t index : {uint16_t{0}, uint16_t{1}, uint16_t{2}, uint16_t{0}}) { // indices, from 96 (padded to 8 bytes)
                bytes.push_back(static_cast<uint8_t>(index & 255));
                bytes.push_back(static_cast<uint8_t>(index >> 8));
            }

            std::string attributes = omitPosition ? "" : R"("POSITION": 0)";
            if (withNormals) attributes += std::string(attributes.empty() ? "" : ", ") + R"("NORMAL": 1)";
            if (withUvs) attributes += std::string(attributes.empty() ? "" : ", ") + R"("TEXCOORD_0": 2)";
            // Where node k is in the file's list of nodes.
            const auto position = [&](int k) { return nested && reversed ? nodeCount - 1 - k : k; };
            std::vector<std::string> nodeJson(static_cast<size_t>(nodeCount));
            for (int i = 0; i < nodeCount; ++i) {
                nodeJson[static_cast<size_t>(position(i))] = R"({"mesh": 0, "name": "node)" + std::to_string(i) + R"(", "translation": [)" + std::to_string(i) +
                                                             R"(, 0, 0])" + (nested && i + 1 < nodeCount ? R"(, "children": [)" + std::to_string(position(i + 1)) + "]" : std::string()) + "}";
            }
            std::string nodes = "[";
            for (size_t i = 0; i < nodeJson.size(); ++i) nodes += (i ? "," : "") + nodeJson[i];
            nodes += "]";
            std::string nodeList = "[";
            if (nested) {
                nodeList += std::to_string(position(0));
            } else {
                for (int i = 0; i < nodeCount; ++i) nodeList += std::string(i ? "," : "") + std::to_string(i);
            }
            nodeList += "]";

            std::ofstream(directory / "model.gltf") << R"({
  "asset": {"version": "2.0"},
  "scene": 0, "scenes": [{"nodes": )" << nodeList << R"(}], "nodes": )" << nodes << R"(,
  "meshes": [{"primitives": [{"attributes": {)" << attributes << "}, \"mode\": " << primitiveMode
                << (indexed ? R"(, "indices": 3)" : "") << (material >= 0 ? ", \"material\": " + std::to_string(material) : std::string())
                << R"(}]}],
  "materials": )" << materials << R"(, "textures": )" << textures << R"(, "images": )" << images << R"(, "samplers": )" << samplers << R"(,
  "buffers": [{"byteLength": )" << bytes.size() << R"(, "uri": "data:application/octet-stream;base64,)" << base64Encode(bytes) << R"("}],
  "bufferViews": [
    {"buffer": 0, "byteOffset": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 36},
    {"buffer": 0, "byteOffset": 72, "byteLength": 24}, {"buffer": 0, "byteOffset": 96, "byteLength": 8}],
  "accessors": [
    {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [1, 1, 0]},
    {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3"},
    {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC2"},
    {"bufferView": 3, "componentType": 5123, "count": 3, "type": "SCALAR"}]
})";
            return directory / "model.gltf";
        }
    };

} // namespace LensTest
