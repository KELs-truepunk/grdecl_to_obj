#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <string>

#include "print/marching_tetrahedra.hpp"
#include "print/print_pipeline.hpp"
#include "print/stl_writer.hpp"

#ifndef GRDECL_SOURCE_DIR
#define GRDECL_SOURCE_DIR "."
#endif

namespace fs = std::filesystem;

int main() {
    const fs::path deck =
        fs::path(GRDECL_SOURCE_DIR) / "ach" / "ach.GRDECL";
    if (!fs::exists(deck)) {
        std::cout << "[SKIP] " << deck << " not found\n";
        return 0;
    }

    const std::string property = grdecl_print::find_property_file(
        deck.string(), "FLUIDS");
    if (property.empty()) {
        std::cerr << "[FAIL] FLUIDS property not found near " << deck << '\n';
        return 1;
    }
    std::cout << "[INFO] property: " << property << '\n';

    grdecl_print::PrintOptions options;
    options.largest_body_only = true;

    const auto started = std::chrono::steady_clock::now();
    const auto result = grdecl_print::build_print_mesh(
        deck.string(), property, "FLUIDS", options);
    const auto elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - started).count();

    if (!result.ok) {
        std::cerr << "[FAIL] " << result.error << '\n';
        return 1;
    }

    const grdecl_print::TriangleMesh mesh{result.vertices};
    const auto validation = grdecl_print::validate_mesh(mesh);
    if (!validation.watertight || !validation.consistent_winding ||
        validation.volume <= 0.0) {
        std::cerr << "[FAIL] mesh validation: " << validation.error
                  << ", volume=" << validation.volume << '\n';
        return 1;
    }

    const fs::path stl = fs::temp_directory_path() / "ach_code5_core.stl";
    if (!grdecl_print::write_binary_stl(stl.string(), mesh)) {
        std::cerr << "[FAIL] cannot write " << stl << '\n';
        return 1;
    }

    std::cout << "[INFO] cells=" << result.selected_cells
              << ", grid=" << result.grid_x << 'x' << result.grid_y << 'x'
              << result.grid_z
              << ", sampled=" << result.sampled_voxels
              << ", bodies=" << result.bodies
              << ", triangles=" << result.triangles
              << ", volume=" << validation.volume << " mm3"
              << ", time=" << elapsed << " s" << '\n';
    std::cout << "[INFO] STL: " << stl << '\n';
    std::cout << "ach print pipeline checks passed\n";
    return 0;
}
