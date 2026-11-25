#include "engine/Tangents.hpp"
#include "util/Log.hpp"

#include <vector>

namespace Lens::Internal {

    bool hasTangents(const MeshData& mesh)
    {
        LENS_LOG_BEGIN(debug, "hasTangents", mesh);
        for (const Vertex& vertex : mesh.vertices) {
            if (vertex.tangent.x != 0.0f || vertex.tangent.y != 0.0f || vertex.tangent.z != 0.0f) {
                { LENS_LOG_END(debug, "hasTangents", true); return true; }
            }
        }
        { LENS_LOG_END(debug, "hasTangents", false); return false; }
    }

    void generateTangents(MeshData& mesh)
    {
        LENS_LOG_BEGIN(debug, "generateTangents", mesh);
        if (hasTangents(mesh)) {
            LENS_RETURN_VOID(debug, "generateTangents");
        }
        // For each triangle: how a step along u and along v moves over the surface. Added up per vertex so shared vertices get a smooth average.
        std::vector<Vec3> alongU(mesh.vertices.size());
        std::vector<Vec3> towardsUp(mesh.vertices.size()); // the way the picture's top lies; images have v growing downwards
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const uint32_t ia = mesh.indices[i];
            const uint32_t ib = mesh.indices[i + 1];
            const uint32_t ic = mesh.indices[i + 2];
            const Vertex& a = mesh.vertices[ia];
            const Vertex& b = mesh.vertices[ib];
            const Vertex& c = mesh.vertices[ic];
            const Vec3 e1 = b.position - a.position;
            const Vec3 e2 = c.position - a.position;
            const float du1 = b.uv.x - a.uv.x;
            const float dv1 = b.uv.y - a.uv.y;
            const float du2 = c.uv.x - a.uv.x;
            const float dv2 = c.uv.y - a.uv.y;
            const float determinant = du1 * dv2 - du2 * dv1;
            if (determinant == 0.0f) {
                continue; // the triangle has no area in the texture: it says nothing about direction
            }
            const float r = 1.0f / determinant;
            const Vec3 u = (e1 * dv2 - e2 * dv1) * r;
            const Vec3 up = (e1 * du2 - e2 * du1) * r; // minus the direction of growing v
            for (const uint32_t index : {ia, ib, ic}) {
                alongU[index] += u;
                towardsUp[index] += up;
            }
        }

        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            Vertex& vertex = mesh.vertices[i];
            const Vec3 normal = vertex.normal;
            Vec3 tangent = alongU[i] - normal * dot(normal, alongU[i]); // perpendicular to the normal
            if (!(length(tangent) > 1e-12f)) {
                // No usable uv direction: any direction along the surface will do.
                const Vec3 helper = std::abs(normal.x) < 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
                tangent = helper - normal * dot(normal, helper);
            }
            tangent = normalize(tangent);
            const float handedness = dot(cross(normal, tangent), towardsUp[i]) < 0.0f ? -1.0f : 1.0f;
            vertex.tangent = Vec4{tangent, handedness};
        }
        LENS_LOG_END(debug, "generateTangents");
    }

} // Lens::Internal
