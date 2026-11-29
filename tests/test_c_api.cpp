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

    fs::remove_all(dir);
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All C API checks passed\n";
    return 0;
}
