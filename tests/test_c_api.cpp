#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "c_api/grdecl_c_api.hpp"

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

void write_file(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    out << content;
}

int count_progress(double, const char* stage, void* user_data) {
    if (stage == nullptr || user_data == nullptr) return 0;
    ++*static_cast<int*>(user_data);
    return 1;
}

int cancel_progress(double, const char*, void*) {
    return 0;
}

} // namespace

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() /
                         ("grdecl_c_api_test_" + std::to_string(stamp));
    fs::create_directories(dir);
    const fs::path deck = dir / "tiny.GRDECL";
    write_file(deck,
               "SPECGRID 1 1 1 /\n"
               "COORD\n"
               "0 0 1000 0 0 2000\n"
               "100 0 1000 100 0 2000\n"
               "100 100 1000 100 100 2000\n"
               "0 100 1000 0 100 2000\n"
               "/\n"
               "ZCORN 1000 1010 1030 1020 1100 1110 1130 1120 /\n"
               "ACTNUM 1 /\n");

    const fs::path props_dir = dir / "paramaters";
    fs::create_directories(props_dir);
    const fs::path property = props_dir / "sat_zones.GRDECL";
    write_file(property, "FLUIDS 5 /\n");

    char buffer[1024] = {0};
    check(grdecl_find_property_file(deck.string().c_str(), "FLUIDS",
                                    buffer, sizeof(buffer)) == 1,
          "c_api: property found");
    check(std::string(buffer) == property.string(), "c_api: property path");

    GrdeclPrintOptionsC options;
    options.code = 5;
    options.size_mm = 140.0;
    options.pitch_mm = 2.0;
    options.vertical_scale = 0.2;
    options.largest_body_only = 1;
    options.layer_pitch_mm = 0.0;
    options.progress = nullptr;
    options.user_data = nullptr;
    options.all_cells = 0;

    GrdeclMeshC mesh;
    check(grdecl_build_print_mesh(deck.string().c_str(), property.string().c_str(),
                                  "FLUIDS", &options, &mesh) == 1,
          std::string("c_api: mesh built (") + grdecl_last_error() + ")");
    check(mesh.triangle_count > 0 && mesh.vertices != nullptr,
          "c_api: mesh data");

    if (mesh.triangle_count > 0 && mesh.vertices != nullptr) {
        const fs::path stl = dir / "body.stl";
        check(grdecl_write_stl(stl.string().c_str(), &mesh) == 1,
              "c_api: STL written");
        check(fs::exists(stl) && fs::file_size(stl) ==
                  static_cast<uintmax_t>(84 + 50 * mesh.triangle_count),
              "c_api: STL size");

        const fs::path obj = dir / "body.obj";
        check(grdecl_write_obj(obj.string().c_str(), &mesh) == 1,
              std::string("c_api: OBJ written (") + grdecl_last_error() + ")");
        check(fs::exists(obj) && fs::file_size(obj) > 0, "c_api: OBJ size");

        const fs::path ply = dir / "body.ply";
        check(grdecl_write_ply(ply.string().c_str(), &mesh) == 1,
              std::string("c_api: PLY written (") + grdecl_last_error() + ")");
        check(fs::exists(ply) && fs::file_size(ply) > 0, "c_api: PLY size");
    }
    grdecl_free_mesh(&mesh);
    check(mesh.vertices == nullptr && mesh.triangle_count == 0,
          "c_api: mesh freed");

    // Режим «все активные ячейки»: свойство и keyword не нужны.
    options.all_cells = 1;
    options.code = -1;
    check(grdecl_build_print_mesh(deck.string().c_str(), "", "",
                                  &options, &mesh) == 1,
          std::string("c_api: all cells built (") + grdecl_last_error() + ")");
    check(mesh.triangle_count > 0, "c_api: all cells mesh data");
    grdecl_free_mesh(&mesh);
    options.all_cells = 0;
    options.code = 5;

    // Прогресс доходит до вызова и передаёт stage; отмена возвращает 0.
    int progress_calls = 0;
    options.progress = count_progress;
    options.user_data = &progress_calls;
    check(grdecl_build_print_mesh(deck.string().c_str(), property.string().c_str(),
                                  "FLUIDS", &options, &mesh) == 1,
          std::string("c_api: mesh built with progress (") + grdecl_last_error() + ")");
    check(progress_calls > 0, "c_api: progress callback invoked");
    grdecl_free_mesh(&mesh);

    options.progress = cancel_progress;
    options.user_data = nullptr;
    check(grdecl_build_print_mesh(deck.string().c_str(), property.string().c_str(),
                                  "FLUIDS", &options, &mesh) == 0,
          "c_api: cancelled build returns 0");
    check(std::string(grdecl_last_error()) == "cancelled",
          "c_api: cancelled error message");
    check(mesh.vertices == nullptr && mesh.triangle_count == 0,
          "c_api: no mesh after cancel");

    // Списки свойств и кодов.
    char keywords[256] = {0};
    check(grdecl_list_property_keywords(property.string().c_str(), keywords,
                                        sizeof(keywords)) == 1,
          "c_api: keywords listed");
    check(std::string(keywords) == "FLUIDS", "c_api: keywords content");

    const int code_count = grdecl_list_property_codes(
        deck.string().c_str(), property.string().c_str(), "FLUIDS", nullptr, 0);
    check(code_count == 1, "c_api: one property code");
    if (code_count >= 1) {
        std::vector<GrdeclCodeInfoC> codes(static_cast<size_t>(code_count));
        check(grdecl_list_property_codes(deck.string().c_str(),
                                         property.string().c_str(), "FLUIDS",
                                         codes.data(), code_count) == code_count,
              "c_api: codes filled");
        check(codes[0].code == 5 && codes[0].total_cells == 1 &&
                  codes[0].active_cells == 1,
              "c_api: code fields");
    }

    // Модель с редактором.
    GrdeclModelC* model = grdecl_model_create();
    check(model != nullptr, "c_api: model created");
    if (model != nullptr) {
        options.progress = nullptr;
        options.user_data = nullptr;
        check(grdecl_model_load_print(model, deck.string().c_str(),
                                      property.string().c_str(), "FLUIDS",
                                      &options) == 1,
              std::string("c_api: model loaded (") + grdecl_last_error() + ")");

        GrdeclStatsC stats;
        check(grdecl_model_stats(model, &stats) == 1 && stats.triangle_count > 0,
              "c_api: model stats");
        check(stats.code == 5 && stats.selected_cells == 1 && stats.bodies == 1 &&
                  stats.volume > 0.0 && stats.watertight == 1 &&
                  std::string(stats.property_keyword) == "FLUIDS",
              "c_api: model statistics match Qt status");
        const double base_min_x = stats.min_x;
        const double base_max_x = stats.max_x;

        check(grdecl_model_edit(model, GRDECL_EDIT_TRANSLATE, 10.0, 0.0, 0.0,
                                0.0) == 1,
              "c_api: model translate");
        check(grdecl_model_stats(model, &stats) == 1 &&
                  stats.min_x > base_min_x && stats.can_undo == 1,
              "c_api: translate applied");

        check(grdecl_model_undo(model) == 1, "c_api: model undo");
        check(grdecl_model_stats(model, &stats) == 1 &&
                  stats.min_x == base_min_x && stats.can_redo == 1,
              "c_api: undo restored");

        check(grdecl_model_redo(model) == 1, "c_api: model redo");
        check(grdecl_model_reset(model) == 1, "c_api: model reset");
        check(grdecl_model_stats(model, &stats) == 1 &&
                  stats.max_x == base_max_x,
              "c_api: reset restored");

        // Taubin-сглаживание доступно через C API (как кнопка в Qt).
        check(grdecl_model_edit(model, GRDECL_EDIT_SMOOTH, 2.0, 0.5,
                                0.0, 0.0) == 1,
              std::string("c_api: model smooth (") + grdecl_last_error() + ")");
        check(grdecl_model_stats(model, &stats) == 1 &&
                  stats.watertight == 1 && stats.can_undo == 1,
              "c_api: smooth keeps watertight and is undoable");
        check(grdecl_model_undo(model) == 1, "c_api: smooth undo");

        GrdeclMeshC model_mesh;
        check(grdecl_model_mesh(model, &model_mesh) == 1 &&
                  model_mesh.triangle_count == stats.triangle_count,
              "c_api: model mesh copy");
        grdecl_free_mesh(&model_mesh);

        const fs::path model_stl = dir / "model.stl";
        const fs::path model_obj = dir / "model.obj";
        const fs::path model_ply = dir / "model.ply";
        check(grdecl_model_export(model, model_stl.string().c_str(),
                                  GRDECL_FORMAT_STL) == 1 &&
                  fs::exists(model_stl),
              "c_api: model STL export");
        check(grdecl_model_export(model, model_obj.string().c_str(),
                                  GRDECL_FORMAT_OBJ) == 1 &&
                  fs::exists(model_obj),
              "c_api: model OBJ export");
        check(grdecl_model_export(model, model_ply.string().c_str(),
                                  GRDECL_FORMAT_PLY) == 1 &&
                  fs::exists(model_ply),
              "c_api: model PLY export");

        // Тот же режим через модель: код -1 и пустой keyword в статистике.
        options.all_cells = 1;
        options.code = -1;
        check(grdecl_model_load_print(model, deck.string().c_str(), "", "",
                                      &options) == 1,
              std::string("c_api: model all cells (") + grdecl_last_error() + ")");
        check(grdecl_model_stats(model, &stats) == 1 &&
                  stats.code == -1 && stats.selected_cells == 1 &&
                  stats.property_keyword[0] == '\0',
              "c_api: model all-cells statistics");
        options.all_cells = 0;
        options.code = 5;

        grdecl_model_destroy(model);
    }

    fs::remove_all(dir);
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All C API checks passed\n";
    return 0;
}
