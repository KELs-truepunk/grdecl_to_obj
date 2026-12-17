#include "c_api/grdecl_c_api.hpp"

#include "editor/mesh_editor.hpp"
#include "grid_builder/grid_builder.hpp"
#include "obj_exporter/obj_exporter.hpp"
#include "parser/deck_validation.hpp"
#include "parser/parser.hpp"
#include "ply_exporter/ply_exporter.hpp"
#include "print/marching_tetrahedra.hpp"
#include "print/mesh_exporters.hpp"
#include "print/print_pipeline.hpp"
#include "print/stl_writer.hpp"
#include "stl_exporter/stl_exporter.hpp"
#include "vtk_exporter/vtk_exporter.hpp"
#include "vtu_exporter/vtu_exporter.hpp"

#include <algorithm>
#include <cmath>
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
    result.all_cells = options->all_cells != 0;
    result.size_mm = options->size_mm;
    result.pitch_mm = options->pitch_mm;
    result.vertical_scale = options->vertical_scale;
    result.largest_body_only = options->largest_body_only != 0;
    result.layer_pitch_mm = options->layer_pitch_mm;
    return result;
}

int copy_mesh(const std::vector<double>& vertices, GrdeclMeshC* mesh) {
    mesh->vertices = nullptr;
    mesh->triangle_count = 0;
    if (vertices.empty()) {
        set_error("mesh is empty");
        return 0;
    }
    double* buffer = new (std::nothrow) double[vertices.size()];
    if (buffer == nullptr) {
        set_error("out of memory");
        return 0;
    }
    std::copy(vertices.begin(), vertices.end(), buffer);
    mesh->vertices = buffer;
    mesh->triangle_count = static_cast<int>(vertices.size() / 9);
    return 1;
}

int write_triangles(const std::string& path, const std::vector<double>& vertices,
                    int format) {
    if (vertices.empty() || vertices.size() % 9 != 0) {
        set_error("invalid mesh");
        return 0;
    }
    const grdecl_print::TriangleMesh triangle_mesh{vertices};
    bool ok = false;
    switch (format) {
        case GRDECL_FORMAT_STL:
            ok = grdecl_print::write_binary_stl(path, triangle_mesh);
            break;
        case GRDECL_FORMAT_OBJ:
            ok = grdecl_print::write_obj(path, triangle_mesh);
            break;
        case GRDECL_FORMAT_PLY:
            ok = grdecl_print::write_ply(path, triangle_mesh);
            break;
        default:
        set_error("unknown export format");
        return 0;
    }
    if (!ok) {
        set_error("cannot write " + path);
        return 0;
    }
    return 1;
}

bool apply_edit(grdecl_editor::MeshEditor& editor, int op,
                double a, double b, double c, double d) {
    switch (op) {
        case GRDECL_EDIT_TRANSLATE:
            return editor.translate(a, b, c);
        case GRDECL_EDIT_ROTATE:
            return editor.rotate(static_cast<int>(a), b);
        case GRDECL_EDIT_SCALE:
            return editor.scale(a, b, c);
        case GRDECL_EDIT_PLACE_ON_TABLE:
            return editor.place_on_table();
        case GRDECL_EDIT_CENTER_XY:
            return editor.center_xy();
        case GRDECL_EDIT_CLIP: {
            grdecl_editor::Plane plane;
            plane.nx = a;
            plane.ny = b;
            plane.nz = c;
            plane.d = d;
            return editor.clip(plane);
        }
        case GRDECL_EDIT_KEEP_LARGEST:
            return editor.keep_largest_component();
        case GRDECL_EDIT_REMOVE_SMALL:
            return editor.remove_small_components(
                static_cast<size_t>(std::max(0.0, a)));
        case GRDECL_EDIT_SMOOTH:
            return editor.smooth(static_cast<int>(a), b);
        default:
            set_error("unknown edit operation");
            return false;
    }
}

} // namespace

// Непрозрачный handle для P/Invoke: состояние редактора печатного меша.
struct GrdeclModelC {
    grdecl_editor::MeshEditor editor;
    int code = 5;
    int selected_cells = 0;
    int bodies = 0;
    std::string property_keyword;
};

// Обычная corner-point сетка: то же состояние редактора, но с GridState.
struct GrdeclGridModelC {
    grdecl_editor::MeshEditor editor;
    std::vector<int> dims;
    int total_cells = 0;
};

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
    const bool all_cells = options != nullptr && options->all_cells != 0;
    if (deck_path == nullptr || mesh == nullptr ||
        (!all_cells && (property_path == nullptr || keyword == nullptr))) {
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
            deck_path, property_path != nullptr ? property_path : "",
            keyword != nullptr ? keyword : "", print_options);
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

int grdecl_list_property_keywords(const char* property_path, char* output,
                                  int output_size) {
    g_last_error.clear();
    if (property_path == nullptr || output == nullptr || output_size <= 0) {
        set_error("invalid argument");
        return 0;
    }
    try {
        const auto keywords =
            grdecl_print::find_property_keywords(property_path);
        std::string joined;
        for (size_t i = 0; i < keywords.size(); ++i) {
            if (i != 0) joined += ';';
            joined += keywords[i];
        }
        const size_t limit = static_cast<size_t>(output_size);
        std::strncpy(output, joined.c_str(), limit - 1);
        output[limit - 1] = '\0';
        return 1;
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
}

int grdecl_list_property_codes(const char* deck_path, const char* property_path,
                               const char* keyword, GrdeclCodeInfoC* output,
                               int max_count) {
    g_last_error.clear();
    if (deck_path == nullptr || property_path == nullptr || keyword == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    try {
        const auto codes = grdecl_print::list_property_codes(
            deck_path, property_path, keyword);
        if (output != nullptr) {
            const int limit = std::max(0, max_count);
            for (int i = 0; i < limit && i < static_cast<int>(codes.size()); ++i) {
                output[i].code = codes[static_cast<size_t>(i)].code;
                output[i].total_cells =
                    static_cast<int>(codes[static_cast<size_t>(i)].total_cells);
                output[i].active_cells =
                    static_cast<int>(codes[static_cast<size_t>(i)].active_cells);
            }
        }
        return static_cast<int>(codes.size());
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
}

GrdeclModelC* grdecl_model_create(void) {
    g_last_error.clear();
    GrdeclModelC* model = new (std::nothrow) GrdeclModelC();
    if (model == nullptr) set_error("out of memory");
    return model;
}

void grdecl_model_destroy(GrdeclModelC* model) {
    delete model;
}

int grdecl_model_load_print(GrdeclModelC* model, const char* deck_path,
                            const char* property_path, const char* keyword,
                            const GrdeclPrintOptionsC* options) {
    g_last_error.clear();
    const bool all_cells = options != nullptr && options->all_cells != 0;
    if (model == nullptr || deck_path == nullptr ||
        (!all_cells && (property_path == nullptr || keyword == nullptr))) {
        set_error("invalid argument");
        return 0;
    }
    try {
        auto print_options = to_options(options);
        if (options != nullptr && options->progress != nullptr) {
            print_options.progress = [&](const char* stage, double fraction) {
                return options->progress(fraction, stage, options->user_data) != 0;
            };
        }
        const auto result = grdecl_print::build_print_mesh(
            deck_path, property_path != nullptr ? property_path : "",
            keyword != nullptr ? keyword : "", print_options);
        if (!result.ok) {
            set_error(result.error);
            return 0;
        }
        if (result.vertices.empty()) {
            set_error("print mesh is empty");
            return 0;
        }
        grdecl_editor::PrintState state;
        state.triangles = result.vertices;
        model->editor.set_print(state);
        // Сохраняем происхождение модели: Qt-просмотрщик показывает эти
        // числа в статусе, панель Petrel должна показывать то же самое.
        model->code = all_cells ? -1
                                : (options != nullptr ? options->code : 5);
        model->selected_cells = static_cast<int>(result.selected_cells);
        model->bodies = static_cast<int>(result.bodies);
        model->property_keyword = result.property_keyword;
        return 1;
    } catch (const grdecl_core::Cancelled&) {
        set_error("cancelled");
        return 0;
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
}

int grdecl_model_mesh(const GrdeclModelC* model, GrdeclMeshC* mesh) {
    g_last_error.clear();
    if (model == nullptr || mesh == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Print) {
        set_error("model is empty");
        return 0;
    }
    return copy_mesh(model->editor.print().triangles, mesh);
}

int grdecl_model_edit(GrdeclModelC* model, int op, double a, double b,
                      double c, double d) {
    g_last_error.clear();
    if (model == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Print) {
        set_error("model is empty");
        return 0;
    }
    bool ok = false;
    try {
        ok = apply_edit(model->editor, op, a, b, c, d);
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
    if (!ok) {
        if (g_last_error.empty()) set_error("edit operation failed");
        return 0;
    }
    return 1;
}

int grdecl_model_undo(GrdeclModelC* model) {
    if (model == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    return model->editor.undo() ? 1 : 0;
}

int grdecl_model_redo(GrdeclModelC* model) {
    if (model == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    return model->editor.redo() ? 1 : 0;
}

int grdecl_model_reset(GrdeclModelC* model) {
    if (model == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() == grdecl_editor::MeshEditor::Kind::None) return 0;
    model->editor.reset();
    return 1;
}

int grdecl_model_stats(const GrdeclModelC* model, GrdeclStatsC* stats) {
    g_last_error.clear();
    if (model == nullptr || stats == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Print) {
        set_error("model is empty");
        return 0;
    }
    const auto& triangles = model->editor.print().triangles;
    if (triangles.empty() || triangles.size() % 9 != 0) {
        set_error("model is empty");
        return 0;
    }
    double min_x = triangles[0], max_x = triangles[0];
    double min_y = triangles[1], max_y = triangles[1];
    double min_z = triangles[2], max_z = triangles[2];
    for (size_t i = 3; i + 2 < triangles.size(); i += 3) {
        min_x = std::min(min_x, triangles[i]);
        max_x = std::max(max_x, triangles[i]);
        min_y = std::min(min_y, triangles[i + 1]);
        max_y = std::max(max_y, triangles[i + 1]);
        min_z = std::min(min_z, triangles[i + 2]);
        max_z = std::max(max_z, triangles[i + 2]);
    }
    stats->triangle_count = static_cast<int>(triangles.size() / 9);
    stats->min_x = min_x;
    stats->min_y = min_y;
    stats->min_z = min_z;
    stats->max_x = max_x;
    stats->max_y = max_y;
    stats->max_z = max_z;
    stats->size_x = max_x - min_x;
    stats->size_y = max_y - min_y;
    stats->size_z = max_z - min_z;
    stats->can_undo = model->editor.can_undo() ? 1 : 0;
    stats->can_redo = model->editor.can_redo() ? 1 : 0;

    // Проверка меша после правок: та же, что делает Qt перед выводом статуса.
    const grdecl_print::TriangleMesh built{triangles};
    const auto validation = grdecl_print::validate_mesh(built);
    stats->code = model->code;
    stats->selected_cells = model->selected_cells;
    stats->bodies = model->bodies;
    stats->volume = grdecl_print::signed_volume(built);
    stats->watertight = validation.watertight ? 1 : 0;
    std::strncpy(stats->property_keyword, model->property_keyword.c_str(),
                 sizeof(stats->property_keyword) - 1);
    stats->property_keyword[sizeof(stats->property_keyword) - 1] = '\0';
    return 1;
}

int grdecl_model_export(const GrdeclModelC* model, const char* path,
                        int format) {
    g_last_error.clear();
    if (model == nullptr || path == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Print) {
        set_error("model is empty");
        return 0;
    }
    return write_triangles(path, model->editor.print().triangles, format);
}

GrdeclGridModelC* grdecl_grid_model_create(void) {
    g_last_error.clear();
    return new (std::nothrow) GrdeclGridModelC();
}

void grdecl_grid_model_destroy(GrdeclGridModelC* model) {
    delete model;
}

int grdecl_grid_model_load(GrdeclGridModelC* model,
                           const char* deck_path,
                           const char* property_path,
                           const char* keyword,
                           double z_scale,
                           int filter_reservoir) {
    g_last_error.clear();
    if (model == nullptr || deck_path == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    try {
        Parser parser(deck_path);
        if (!parser.load()) {
            set_error(std::string("cannot open ") + deck_path);
            return 0;
        }
        const std::vector<int> dims = parser.get_specgrid();
        if (dims.size() != 3 || dims[0] <= 0 || dims[1] <= 0 || dims[2] <= 0) {
            set_error("SPECGRID is missing or invalid");
            return 0;
        }
        const size_t total = static_cast<size_t>(dims[0]) *
                             static_cast<size_t>(dims[1]) *
                             static_cast<size_t>(dims[2]);

        std::vector<Parser::KeywordRequest> requests;
        for (const char* name : {"COORD", "ZCORN", "ACTNUM"}) {
            Parser::KeywordRequest request;
            request.keyword = name;
            requests.push_back(request);
        }
        const bool has_keyword = keyword != nullptr && keyword[0] != '\0';
        if (has_keyword) {
            Parser::KeywordRequest request;
            request.keyword = keyword;
            requests.push_back(request);
        }
        parser.parse_keywords(requests);

        grdecl_core::DeckArraySizes sizes;
        sizes.coords = requests[0].values.size();
        sizes.zcorn = requests[1].values.size();
        sizes.actnum = requests[2].values.size();
        std::string error;
        if (!grdecl_core::validate_deck_sizes(dims, sizes, error)) {
            set_error(error);
            return 0;
        }

        std::vector<float> prop_values;
        if (has_keyword) {
            prop_values = requests[3].values;
            if (prop_values.empty() && property_path != nullptr &&
                property_path[0] != '\0') {
                Parser prop(property_path);
                if (!prop.load()) {
                    set_error(std::string("cannot open property file ") + property_path);
                    return 0;
                }
                prop_values = prop.parse_keyword(keyword);
            }
            if (!prop_values.empty() &&
                !grdecl_core::validate_property_size(
                    dims, prop_values.size(), keyword,
                    property_path != nullptr ? property_path : "", error)) {
                set_error(error);
                return 0;
            }
        }

        std::vector<float> actnum = requests[2].values;
        if (actnum.empty()) actnum.assign(total, 1.0f);
        if (filter_reservoir != 0) {
            if (prop_values.size() != total) {
                set_error("FLUIDS filter requires a property with one value per cell");
                return 0;
            }
            for (size_t i = 0; i < total; ++i) {
                if (prop_values[i] < 4.5f || prop_values[i] > 5.5f) {
                    actnum[i] = 0.0f;
                }
            }
        }

        const float z = static_cast<float>(std::max(0.01, z_scale));
        const auto built = GridBuilder::build_mesh_grid(
            dims, requests[0].values, requests[1].values, actnum,
            prop_values, z);
        if (built.vertices.empty()) {
            set_error("grid is empty");
            return 0;
        }

        grdecl_editor::GridState state;
        state.dims = dims;
        state.vertices = built.vertices;
        state.scalars = built.scalars;
        state.active.assign(total, 0);
        for (size_t c = 0; c < total; ++c) {
            state.active[c] = (c < actnum.size() && actnum[c] >= 0.5f) ? 1 : 0;
        }
        for (int k = 0; k < dims[2]; ++k) {
            for (int j = 0; j < dims[1]; ++j) {
                for (int i = 0; i < dims[0]; ++i) {
                    const size_t cell =
                        (static_cast<size_t>(k) * dims[1] + j) * dims[0] + i;
                    if (cell < state.active.size() && state.active[cell] != 0) {
                        state.cell_indices.push_back(cell);
                    }
                }
            }
        }
        if (state.cell_indices.empty()) {
            set_error("no active cells");
            return 0;
        }
        model->editor.set_grid(state);
        model->dims = dims;
        model->total_cells = static_cast<int>(total);
        return 1;
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
}

void grdecl_free_grid_mesh(GrdeclGridMeshC* mesh) {
    if (mesh == nullptr) return;
    delete[] mesh->vertices;
    delete[] mesh->scalars;
    delete[] mesh->cell_indices;
    mesh->vertices = nullptr;
    mesh->scalars = nullptr;
    mesh->cell_indices = nullptr;
    mesh->cell_count = 0;
    mesh->scalar_count = 0;
    mesh->index_count = 0;
}

int grdecl_grid_model_mesh(const GrdeclGridModelC* model,
                           GrdeclGridMeshC* mesh) {
    g_last_error.clear();
    if (model == nullptr || mesh == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    mesh->vertices = nullptr;
    mesh->scalars = nullptr;
    mesh->cell_indices = nullptr;
    mesh->cell_count = 0;
    mesh->scalar_count = 0;
    mesh->index_count = 0;
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Grid) {
        set_error("grid model is empty");
        return 0;
    }
    const auto& grid = model->editor.grid();
    if (grid.vertices.empty()) {
        set_error("grid is empty");
        return 0;
    }
    mesh->vertices = new (std::nothrow) float[grid.vertices.size()];
    if (mesh->vertices == nullptr) {
        set_error("out of memory");
        return 0;
    }
    std::copy(grid.vertices.begin(), grid.vertices.end(), mesh->vertices);
    mesh->cell_count = static_cast<int>(grid.vertices.size() / 24);
    if (!grid.scalars.empty()) {
        mesh->scalars = new (std::nothrow) float[grid.scalars.size()];
        if (mesh->scalars == nullptr) {
            grdecl_free_grid_mesh(mesh);
            set_error("out of memory");
            return 0;
        }
        std::copy(grid.scalars.begin(), grid.scalars.end(), mesh->scalars);
        mesh->scalar_count = static_cast<int>(grid.scalars.size());
    }
    if (!grid.cell_indices.empty()) {
        mesh->cell_indices = new (std::nothrow) int[grid.cell_indices.size()];
        if (mesh->cell_indices == nullptr) {
            grdecl_free_grid_mesh(mesh);
            set_error("out of memory");
            return 0;
        }
        for (size_t i = 0; i < grid.cell_indices.size(); ++i) {
            mesh->cell_indices[i] = static_cast<int>(grid.cell_indices[i]);
        }
        mesh->index_count = static_cast<int>(grid.cell_indices.size());
    }
    return 1;
}

int grdecl_grid_model_edit(GrdeclGridModelC* model, int op,
                           double a, double b, double c, double d) {
    g_last_error.clear();
    if (model == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Grid) {
        set_error("grid model is empty");
        return 0;
    }
    if (op == GRDECL_EDIT_SMOOTH) {
        set_error("smoothing is only available for the print mesh");
        return 0;
    }
    bool ok = false;
    try {
        ok = apply_edit(model->editor, op, a, b, c, d);
    } catch (const std::exception& e) {
        set_error(e.what());
        return 0;
    }
    if (!ok) {
        if (g_last_error.empty()) set_error("edit operation failed");
        return 0;
    }
    return 1;
}

int grdecl_grid_model_undo(GrdeclGridModelC* model) {
    if (model == nullptr) return 0;
    return model->editor.undo() ? 1 : 0;
}

int grdecl_grid_model_redo(GrdeclGridModelC* model) {
    if (model == nullptr) return 0;
    return model->editor.redo() ? 1 : 0;
}

int grdecl_grid_model_reset(GrdeclGridModelC* model) {
    if (model == nullptr) return 0;
    if (model->editor.kind() == grdecl_editor::MeshEditor::Kind::None) return 0;
    model->editor.reset();
    return 1;
}

int grdecl_grid_model_stats(const GrdeclGridModelC* model,
                            GrdeclGridStatsC* stats) {
    g_last_error.clear();
    if (model == nullptr || stats == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Grid) {
        set_error("grid model is empty");
        return 0;
    }
    const auto& grid = model->editor.grid();
    if (grid.dims.size() == 3) {
        stats->dim_x = grid.dims[0];
        stats->dim_y = grid.dims[1];
        stats->dim_z = grid.dims[2];
    } else {
        stats->dim_x = stats->dim_y = stats->dim_z = 0;
    }
    stats->total_cells = model->total_cells;
    stats->active_cells = static_cast<int>(grid.cell_indices.size());
    stats->can_undo = model->editor.can_undo() ? 1 : 0;
    stats->can_redo = model->editor.can_redo() ? 1 : 0;
    stats->min_x = stats->min_y = stats->min_z = 0.0;
    stats->max_x = stats->max_y = stats->max_z = 0.0;
    if (!grid.vertices.empty()) {
        stats->min_x = stats->max_x = grid.vertices[0];
        stats->min_y = stats->max_y = grid.vertices[1];
        stats->min_z = stats->max_z = grid.vertices[2];
        for (size_t i = 3; i + 2 < grid.vertices.size(); i += 3) {
            stats->min_x = std::min(stats->min_x,
                                    static_cast<double>(grid.vertices[i]));
            stats->max_x = std::max(stats->max_x,
                                    static_cast<double>(grid.vertices[i]));
            stats->min_y = std::min(stats->min_y,
                                    static_cast<double>(grid.vertices[i + 1]));
            stats->max_y = std::max(stats->max_y,
                                    static_cast<double>(grid.vertices[i + 1]));
            stats->min_z = std::min(stats->min_z,
                                    static_cast<double>(grid.vertices[i + 2]));
            stats->max_z = std::max(stats->max_z,
                                    static_cast<double>(grid.vertices[i + 2]));
        }
    }
    return 1;
}

int grdecl_grid_model_export(const GrdeclGridModelC* model,
                             const char* path, int format) {
    g_last_error.clear();
    if (model == nullptr || path == nullptr) {
        set_error("invalid argument");
        return 0;
    }
    if (model->editor.kind() != grdecl_editor::MeshEditor::Kind::Grid) {
        set_error("grid model is empty");
        return 0;
    }
    const auto& vertices = model->editor.grid().vertices;
    if (vertices.empty()) {
        set_error("grid is empty");
        return 0;
    }
    bool ok = false;
    switch (format) {
        case GRDECL_FORMAT_STL:
            ok = StlExporter::export_to_stl(path, vertices);
            break;
        case GRDECL_FORMAT_GRID_OBJ:
            ok = ObjExporter::export_cells(path, vertices, true, 10.0f);
            break;
        case GRDECL_FORMAT_GRID_PLY:
            ok = PlyExporter::export_to_ply(path, vertices, true);
            break;
        case GRDECL_FORMAT_VTK:
            ok = VtkExporter::export_to_vtk(path, vertices);
            break;
        case GRDECL_FORMAT_VTU:
            ok = VtuExporter::export_to_vtu(path, vertices);
            break;
        default:
            set_error("unknown grid export format");
            return 0;
    }
    if (!ok) {
        set_error(std::string("cannot write ") + path);
        return 0;
    }
    return 1;
}

const char* grdecl_last_error() {
    return g_last_error.c_str();
}

} // extern "C"
