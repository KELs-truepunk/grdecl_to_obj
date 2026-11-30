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

bool read_binary_stl(const std::string& path, TriangleMesh& mesh) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;

    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 84) return false;
    in.seekg(0, std::ios::beg);

    std::array<char, 80> header{};
    in.read(header.data(), header.size());
    uint32_t count = 0;
    in.read(reinterpret_cast<char*>(&count), sizeof(count));
    if (!in || count == 0) return false;

    const std::streamoff expected = 84 + 50 * static_cast<std::streamoff>(count);
    if (size != expected) return false;

    mesh.vertices.clear();
    mesh.vertices.reserve(static_cast<size_t>(count) * 9);
    for (uint32_t triangle = 0; triangle < count; ++triangle) {
        std::array<float, 12> facet{}; // нормаль + 9 координат
        in.read(reinterpret_cast<char*>(facet.data()), sizeof(facet));
        uint16_t attribute = 0;
        in.read(reinterpret_cast<char*>(&attribute), sizeof(attribute));
        if (!in) {
            mesh.vertices.clear();
            return false;
        }
        for (size_t i = 3; i < facet.size(); ++i) {
            mesh.vertices.push_back(static_cast<double>(facet[i]));
        }
    }
    return true;
}

} // namespace grdecl_print
