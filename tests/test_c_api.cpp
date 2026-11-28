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
    }
    grdecl_free_mesh(&mesh);
    check(mesh.vertices == nullptr && mesh.triangle_count == 0,
          "c_api: mesh freed");

    fs::remove_all(dir);
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All C API checks passed\n";
    return 0;
}
