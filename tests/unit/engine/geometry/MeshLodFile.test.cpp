// Tests of the file of mesh levels: what is written is read back, damaged files are refused with a reason and never read past their end, and a model gets its levels only when the file fits it.
#include <doctest/doctest.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <lens/core/Shapes.hpp>
#include "engine/geometry/MeshLodFile.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    MeshLodSet setFor(const MeshData& mesh)
    {
        MeshLodSet set;
        set.vertexCount = static_cast<uint32_t>(mesh.vertices.size());
        set.indexCount = static_cast<uint32_t>(mesh.indices.size());
        set.lods.push_back({std::vector<uint32_t>(mesh.indices.begin(), mesh.indices.begin() + 18), 0.02f});
        set.lods.push_back({std::vector<uint32_t>(mesh.indices.begin(), mesh.indices.begin() + 6), 0.1f});
        return set;
    }

    struct Folder {
        std::filesystem::path path;
        explicit Folder(const char* name) : path(std::filesystem::temp_directory_path() / (std::string("lens_mesh_lod_") + name)) { std::filesystem::remove_all(path); std::filesystem::create_directories(path); }
        ~Folder() { std::filesystem::remove_all(path); }
    };

    void write(const std::filesystem::path& path, const std::vector<uint8_t>& bytes)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }

} // namespace

TEST_CASE("what is written is read back, for a model of several meshes, some without levels")
{
    const MeshData cube = makeCube();
    const std::vector<MeshLodSet> in = {setFor(cube), MeshLodSet{4, 6, {}}, setFor(cube)};
    const std::vector<MeshLodSet> out = parseMeshLods(writeMeshLods(in));
    REQUIRE(out.size() == 3);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(out[i].vertexCount == in[i].vertexCount);
        CHECK(out[i].indexCount == in[i].indexCount);
        REQUIRE(out[i].lods.size() == in[i].lods.size());
        for (size_t l = 0; l < in[i].lods.size(); ++l) {
            CHECK(out[i].lods[l].indices == in[i].lods[l].indices);
            CHECK(out[i].lods[l].error == in[i].lods[l].error);
        }
    }
    CHECK(parseMeshLods(writeMeshLods({})).empty());
}

TEST_CASE("damaged files are refused with a reason, and every cut of a file is refused")
{
    const MeshData cube = makeCube();
    const std::vector<uint8_t> good = writeMeshLods({setFor(cube)});
    CHECK_THROWS_WITH_AS(static_cast<void>(parseMeshLods({})), doctest::Contains("not a file"), std::runtime_error);
    std::vector<uint8_t> bad = good;
    bad[0] = 'X';
    CHECK_THROWS_WITH_AS(static_cast<void>(parseMeshLods(bad)), doctest::Contains("not a file"), std::runtime_error);
    bad = good;
    bad[4] = 9;
    CHECK_THROWS_WITH_AS(static_cast<void>(parseMeshLods(bad)), doctest::Contains("version"), std::runtime_error);
    for (size_t cut = 0; cut < good.size(); cut += 5) {
        const std::vector<uint8_t> shorter(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(cut));
        CHECK_THROWS_AS(static_cast<void>(parseMeshLods(shorter)), std::runtime_error);
    }
    bad = good;
    bad.push_back(0);
    CHECK_THROWS_WITH_AS(static_cast<void>(parseMeshLods(bad)), doctest::Contains("after the last"), std::runtime_error);
    // An index past the mesh's vertices, a level that is not coarser, a count that asks for more than the file has.
    MeshLodSet outside = setFor(cube);
    outside.lods[0].indices[0] = outside.vertexCount;
    CHECK_THROWS_WITH_AS(static_cast<void>(parseMeshLods(writeMeshLods({outside}))), doctest::Contains("past the vertices"), std::runtime_error);
    MeshLodSet notCoarser = setFor(cube);
    notCoarser.lods[1].error = 0.001f;
    CHECK_THROWS_WITH_AS(static_cast<void>(parseMeshLods(writeMeshLods({notCoarser}))), doctest::Contains("do not get coarser"), std::runtime_error);
    MeshLodSet huge = setFor(cube);
    std::vector<uint8_t> hugeBytes = writeMeshLods({huge});
    const uint32_t big = 0x7FFFFFFF;
    std::memcpy(hugeBytes.data() + 12 + 12 + 4, &big, 4); // the first level's index count
    CHECK_THROWS_AS(static_cast<void>(parseMeshLods(hugeBytes)), std::runtime_error);
}

TEST_CASE("a model gets its levels from the file beside it when the file fits, and is left as it is when it does not")
{
    Folder folder("attach");
    const std::filesystem::path model = folder.path / "castle.gltf";
    const MeshData cube = makeCube();
    CHECK(meshLodPath(model) == folder.path / "castle.lods");

    std::vector<MeshData> meshes = {cube, cube};
    CHECK(attachMeshLods(meshes, model) == 0); // no file

    write(meshLodPath(model), writeMeshLods({setFor(cube), MeshLodSet{static_cast<uint32_t>(cube.vertices.size()), static_cast<uint32_t>(cube.indices.size()), {}}}));
    CHECK(attachMeshLods(meshes, model) == 1);
    CHECK(meshes[0].lods.size() == 2);
    CHECK(meshes[1].lods.empty());

    std::vector<MeshData> fewer = {cube};
    CHECK(attachMeshLods(fewer, model) == 0); // made for two meshes
    CHECK(fewer[0].lods.empty());

    MeshData changed = cube;
    changed.indices.resize(changed.indices.size() - 3);
    std::vector<MeshData> other = {changed, cube};
    CHECK(attachMeshLods(other, model) == 0); // the first mesh is not the one the levels were made for
    CHECK(other[1].lods.empty());

    write(meshLodPath(model), {1, 2, 3});
    std::vector<MeshData> damaged = {cube, cube};
    CHECK(attachMeshLods(damaged, model) == 0);
}
