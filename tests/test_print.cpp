#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "print/marching_tetrahedra.hpp"
#include "print/print_pipeline.hpp"
#include "print/stl_writer.hpp"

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
    if (!out.is_open()) {
        check(false, "cannot write " + path.string());
        return;
    }
    out << content;
}

void test_marching_tetrahedra_box() {
    constexpr size_t n = 10;
    std::vector<uint8_t> occupancy(n * n * n, 0);
    for (size_t z = 2; z < 8; ++z) {
        for (size_t y = 2; y < 8; ++y) {
            for (size_t x = 2; x < 8; ++x) {
                occupancy[(z * n + y) * n + x] = 1;
            }
        }
    }

    const auto mesh = grdecl_print::polygonize(occupancy, n, n, n, 1, 1, 1);
    check(mesh.vertices.size() > 0, "box: triangles generated");
    const auto validation = grdecl_print::validate_mesh(mesh);
    check(validation.watertight, "box: watertight (" + validation.error + ")");
    check(validation.consistent_winding,
          "box: consistent winding (" + validation.error + ")");
    check(validation.volume > 0.0, "box: outward normals");
    check(validation.volume > 100.0 && validation.volume < 216.0,
          "box: volume is close to 6x6x6 with 0.55 iso-level");

    std::cout << "[INFO] box: " << mesh.vertices.size() / 9 << " triangles, volume="
              << validation.volume << '\n';
}

void test_single_cell_deck() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() /
                         ("grdecl_print_test_" + std::to_string(stamp));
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
    // Mel экспортирует свойство как SAT_ZONES — проверяем авто-подстановку,
    // хотя GUI/API по-прежнему запрашивает FLUIDS.
    write_file(property, "SAT_ZONES 5 /\n");

    check(grdecl_print::find_property_file(deck.string(), "FLUIDS") == property.string(),
          "deck: property auto-discovery in paramaters/");

    grdecl_print::PrintOptions options;
    options.pitch_mm = 2.0;
    options.vertical_scale = 0.2;
    options.largest_body_only = true;

    const auto result = grdecl_print::build_print_mesh(
        deck.string(), property.string(), "FLUIDS", options);
    check(result.ok, "deck: print mesh built (" + result.error + ")");
    if (!result.ok) {
        fs::remove_all(dir);
        return;
    }

    check(result.property_keyword == "SAT_ZONES",
          "deck: FLUIDS request resolved to SAT_ZONES");
    check(result.selected_cells == 1, "deck: selected cell count");
    check(result.triangles > 0, "deck: triangles generated");
    check(result.bodies == 1, "deck: one connected body");
    check(result.grid_x > 3 && result.grid_y > 3 && result.grid_z > 3,
          "deck: sampling grid dimensions");

    const grdecl_print::TriangleMesh mesh{result.vertices};
    const auto validation = grdecl_print::validate_mesh(mesh);
    check(validation.watertight, "deck: watertight (" + validation.error + ")");
    check(validation.consistent_winding,
          "deck: consistent winding (" + validation.error + ")");
    check(validation.volume > 0.0, "deck: outward normals");

    const fs::path stl = dir / "body.stl";
    check(grdecl_print::write_binary_stl(stl.string(), mesh),
          "deck: STL written");
    check(fs::exists(stl) && fs::file_size(stl) ==
              static_cast<uintmax_t>(84 + 50 * result.triangles),
          "deck: binary STL size");

    std::cout << "[INFO] deck: " << result.triangles << " triangles, grid "
              << result.grid_x << "x" << result.grid_y << "x" << result.grid_z
              << ", volume=" << validation.volume << " mm3\n";

    fs::remove_all(dir);
}

} // namespace

int main() {
    test_marching_tetrahedra_box();
    test_single_cell_deck();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All print pipeline checks passed\n";
    return 0;
}
