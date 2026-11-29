#include "c_api/grdecl_c_api.hpp"

#include "print/marching_tetrahedra.hpp"
#include "print/mesh_exporters.hpp"
#include "print/print_pipeline.hpp"
#include "print/stl_writer.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <new>
#include <string>
#include <vector>

namespace {

thread_local std::string g_last_error;

void set_error(const std::string& message) {
    g_last_error = message;
}

grdecl_print::PrintOptions to_options(const GrdeclPrintOptionsC* options) {
    grdecl_print::PrintOptions result;
    if (options == nullptr) return result;

    result.code = options->code;
    result.size_mm = options->size_mm;
    result.pitch_mm = options->pitch_mm;
    result.vertical_scale = options->vertical_scale;
    result.largest_body_only = options->largest_body_only != 0;
    result.layer_pitch_mm = options->layer_pitch_mm;
    return result;
}

} // namespace

extern "C" {

int grdecl_find_property_file(const char* deck_path, const char* keyword,
                              char* output, int output_size) {
    g_last_error.clear();
    if (deck_path == nullptr || keyword == nullptr || output == nullptr ||
        output_size <= 0) {
        set_error("invalid argument");
        return 0;
    }
    try {
        const std::string found =
            grdecl_print::find_property_file(deck_path, keyword);
        if (found.empty()) {
            set_error(std::string("property '") + keyword + "' not found near deck");
            return 0;
        }
        const size_t limit = static_cast<size_t>(output_size);
        std::strncpy(output, found.c_str(), limit - 1);
        output[limit - 1] = '\0';
        return 1;
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
}

int grdecl_build_print_mesh(const char* deck_path, const char* property_path,
                            const char* keyword,
                            const GrdeclPrintOptionsC* options,
                            GrdeclMeshC* mesh) {
    g_last_error.clear();
    if (deck_path == nullptr || property_path == nullptr || keyword == nullptr ||
        mesh == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    mesh->vertices = nullptr;
    mesh->triangle_count = 0;

    grdecl_print::PrintResult result;
    try {
        auto print_options = to_options(options);
        if (options != nullptr && options->progress != nullptr) {
            print_options.progress = [&](const char* stage, double fraction) {
                return options->progress(fraction, stage, options->user_data) != 0;
            };
        }
        result = grdecl_print::build_print_mesh(
            deck_path, property_path, keyword, print_options);
    } catch (const grdecl_core::Cancelled&) {
        set_error("cancelled");
        return 0;
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
    if (!result.ok) {
        set_error(result.error);
        return 0;
    }
    if (result.vertices.empty()) {
        set_error("print mesh is empty");
        return 0;
    }

    double* buffer = new (std::nothrow) double[result.vertices.size()];
    if (buffer == nullptr) {
        set_error("out of memory");
        return 0;
    }
    std::copy(result.vertices.begin(), result.vertices.end(), buffer);
    mesh->vertices = buffer;
    mesh->triangle_count = static_cast<int>(result.triangles);
    return 1;
}

void grdecl_free_mesh(GrdeclMeshC* mesh) {
    if (mesh == nullptr) return;
    delete[] mesh->vertices;
    mesh->vertices = nullptr;
    mesh->triangle_count = 0;
}

int grdecl_write_stl(const char* path, const GrdeclMeshC* mesh) {
    g_last_error.clear();
    if (path == nullptr || mesh == nullptr || mesh->vertices == nullptr ||
        mesh->triangle_count <= 0) {
        set_error("invalid mesh");
        return 0;
    }
    grdecl_print::TriangleMesh triangle_mesh;
    const size_t count = static_cast<size_t>(mesh->triangle_count) * 9;
    triangle_mesh.vertices.assign(mesh->vertices, mesh->vertices + count);
    if (!grdecl_print::write_binary_stl(path, triangle_mesh)) {
        set_error(std::string("cannot write STL: ") + path);
        return 0;
    }
    return 1;
}

int grdecl_write_obj(const char* path, const GrdeclMeshC* mesh) {
    g_last_error.clear();
    if (path == nullptr || mesh == nullptr || mesh->vertices == nullptr ||
        mesh->triangle_count <= 0) {
        set_error("invalid mesh");
        return 0;
    }
    grdecl_print::TriangleMesh triangle_mesh;
    const size_t count = static_cast<size_t>(mesh->triangle_count) * 9;
    triangle_mesh.vertices.assign(mesh->vertices, mesh->vertices + count);
    if (!grdecl_print::write_obj(path, triangle_mesh)) {
        set_error(std::string("cannot write OBJ: ") + path);
        return 0;
    }
    return 1;
}

int grdecl_write_ply(const char* path, const GrdeclMeshC* mesh) {
    g_last_error.clear();
    if (path == nullptr || mesh == nullptr || mesh->vertices == nullptr ||
        mesh->triangle_count <= 0) {
        set_error("invalid mesh");
        return 0;
    }
    grdecl_print::TriangleMesh triangle_mesh;
    const size_t count = static_cast<size_t>(mesh->triangle_count) * 9;
    triangle_mesh.vertices.assign(mesh->vertices, mesh->vertices + count);
    if (!grdecl_print::write_ply(path, triangle_mesh)) {
        set_error(std::string("cannot write PLY: ") + path);
        return 0;
    }
    return 1;
}

const char* grdecl_last_error() {
    return g_last_error.c_str();
}

} // extern "C"
