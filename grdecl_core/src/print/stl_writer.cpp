#include "print/stl_writer.hpp"

#include "print/marching_tetrahedra.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace grdecl_print {

bool write_binary_stl(const std::string& path, const TriangleMesh& mesh) {
    if (mesh.vertices.size() % 9 != 0) return false;

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;

    std::array<char, 80> header{};
    const char* title = "grdecl_core watertight body";
    std::strncpy(header.data(), title, header.size() - 1);
    out.write(header.data(), header.size());

    const uint32_t count = static_cast<uint32_t>(mesh.vertices.size() / 9);
    out.write(reinterpret_cast<const char*>(&count), sizeof(count));

    for (size_t i = 0; i < mesh.vertices.size(); i += 9) {
        const float a[3] = {
            static_cast<float>(mesh.vertices[i]),
            static_cast<float>(mesh.vertices[i + 1]),
            static_cast<float>(mesh.vertices[i + 2])
        };
        const float b[3] = {
            static_cast<float>(mesh.vertices[i + 3]),
            static_cast<float>(mesh.vertices[i + 4]),
            static_cast<float>(mesh.vertices[i + 5])
        };
        const float c[3] = {
            static_cast<float>(mesh.vertices[i + 6]),
            static_cast<float>(mesh.vertices[i + 7]),
            static_cast<float>(mesh.vertices[i + 8])
        };
        const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const float ac[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        float normal[3] = {
            ab[1] * ac[2] - ab[2] * ac[1],
            ab[2] * ac[0] - ab[0] * ac[2],
            ab[0] * ac[1] - ab[1] * ac[0]
        };
        const float length = std::sqrt(normal[0] * normal[0] +
                                       normal[1] * normal[1] +
                                       normal[2] * normal[2]);
        if (length > 0.0f) {
            for (float& component : normal) component /= length;
        }

        out.write(reinterpret_cast<const char*>(normal), sizeof(normal));
        out.write(reinterpret_cast<const char*>(a), sizeof(a));
        out.write(reinterpret_cast<const char*>(b), sizeof(b));
        out.write(reinterpret_cast<const char*>(c), sizeof(c));
        const uint16_t attribute = 0;
        out.write(reinterpret_cast<const char*>(&attribute), sizeof(attribute));
    }
    return out.good();
}

} // namespace grdecl_print
