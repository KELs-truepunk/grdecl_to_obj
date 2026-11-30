#include "print/mesh_exporters.hpp"

#include "print/marching_tetrahedra.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>

namespace grdecl_print {

namespace {

bool valid(const TriangleMesh& mesh) {
    if (mesh.vertices.size() % 9 != 0) {
        std::cerr << "[_] mesh_exporters: invalid triangle mesh\n";
        return false;
    }
    return true;
}

} // namespace

bool write_obj(const std::string& path, const TriangleMesh& mesh) {
    if (!valid(mesh)) return false;
    std::ofstream file(path);
    if (!file.is_open()) {
        std::cerr << "[_] mesh_exporters: cannot open " << path << '\n';
        return false;
    }

    // Одинаковые вершины соседних треугольников храним один раз.
    std::map<std::array<double, 3>, int> unique;
    int next_id = 1;
    auto vertex_id = [&](const double* p) {
        const std::array<double, 3> key{{p[0], p[1], p[2]}};
        const auto it = unique.find(key);
        if (it != unique.end()) return it->second;
        const int id = next_id++;
        unique.emplace(key, id);
        file << "v " << key[0] << ' ' << key[1] << ' ' << key[2] << '\n';
        return id;
    };

    file << "# GRDECL print mesh\n";
    for (size_t i = 0; i < mesh.vertices.size(); i += 9) {
        const int a = vertex_id(&mesh.vertices[i + 0]);
        const int b = vertex_id(&mesh.vertices[i + 3]);
        const int c = vertex_id(&mesh.vertices[i + 6]);
        file << "f " << a << ' ' << b << ' ' << c << '\n';
    }
    return file.good();
}

bool write_ply(const std::string& path, const TriangleMesh& mesh, bool binary) {
    if (!valid(mesh)) return false;
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "[_] mesh_exporters: cannot open " << path << '\n';
        return false;
    }

    const size_t vertex_count = mesh.vertices.size() / 3;
    const size_t face_count = mesh.vertices.size() / 9;
    file << "ply\n";
    file << (binary ? "format binary_little_endian 1.0\n"
                    : "format ascii 1.0\n");
    file << "element vertex " << vertex_count << '\n';
    file << "property float x\nproperty float y\nproperty float z\n";
    file << "element face " << face_count << '\n';
    file << "property list uchar int vertex_indices\n";
    file << "end_header\n";
    if (!file.good()) return false;

    if (binary) {
        for (const double value : mesh.vertices) {
            const float v = static_cast<float>(value);
            file.write(reinterpret_cast<const char*>(&v), sizeof(v));
        }
        for (size_t i = 0; i < vertex_count; ++i) {
            const uint8_t count = 3;
            const int32_t ids[3] = {
                static_cast<int32_t>(i * 3 + 0),
                static_cast<int32_t>(i * 3 + 1),
                static_cast<int32_t>(i * 3 + 2)
            };
            file.write(reinterpret_cast<const char*>(&count), sizeof(count));
            file.write(reinterpret_cast<const char*>(ids), sizeof(ids));
        }
    } else {
        for (size_t i = 0; i < mesh.vertices.size(); i += 3) {
            file << mesh.vertices[i] << ' ' << mesh.vertices[i + 1] << ' '
                 << mesh.vertices[i + 2] << '\n';
        }
        for (size_t i = 0; i < vertex_count; ++i) {
            file << "3 " << i * 3 + 0 << ' ' << i * 3 + 1 << ' '
                 << i * 3 + 2 << '\n';
        }
    }
    return file.good();
}

} // namespace grdecl_print
