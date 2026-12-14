#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "editor/mesh_editor.hpp"
#include "obj_exporter/obj_exporter.hpp"
#include "print/marching_tetrahedra.hpp"
#include "print/mesh_exporters.hpp"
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

size_t count_lines_with(const fs::path& path, const std::string& prefix) {
    std::ifstream in(path);
    std::string line;
    size_t count = 0;
    while (std::getline(in, line)) {
        if (line.compare(0, prefix.size(), prefix) == 0) ++count;
    }
    return count;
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

    const std::string deck_content =
        "SPECGRID 1 1 1 /\n"
        "COORD\n"
        "0 0 1000 0 0 2000\n"
        "100 0 1000 100 0 2000\n"
        "100 100 1000 100 100 2000\n"
        "0 100 1000 0 100 2000\n"
        "/\n"
        "ZCORN 1000 1010 1030 1020 1100 1110 1130 1120 /\n"
        "ACTNUM 1 /\n";
    write_file(deck, deck_content);

    // Усечённый ZCORN должен отвергаться с именем keyword и точными числами.
    const fs::path broken = dir / "broken.GRDECL";
    const std::string zcorn_line =
        "ZCORN 1000 1010 1030 1020 1100 1110 1130 1120 /\n";
    const size_t zcorn_pos = deck_content.find(zcorn_line);
    check(zcorn_pos != std::string::npos, "broken deck: ZCORN section found");
    write_file(broken, deck_content.substr(0, zcorn_pos) +
                           "ZCORN 1000 1010 1030 1020 1100 1110 1130 /\n" +
                           "ACTNUM 1 /\n");

    const fs::path props_dir = dir / "paramaters";
    fs::create_directories(props_dir);
    const fs::path property = props_dir / "sat_zones.GRDECL";
    // Mel экспортирует свойство как SAT_ZONES — проверяем авто-подстановку,
    // хотя GUI/API по-прежнему запрашивает FLUIDS.
    write_file(property, "SAT_ZONES 5 /\n");

    check(grdecl_print::find_property_file(deck.string(), "FLUIDS") == property.string(),
          "deck: property auto-discovery in paramaters/");

    const auto keywords = grdecl_print::find_property_keywords(property.string());
    check(!keywords.empty() && keywords.front() == "SAT_ZONES",
          "deck: available property keywords detected");
    const auto codes = grdecl_print::list_property_codes(
        deck.string(), property.string(), "SAT_ZONES");
    check(codes.size() == 1 && codes[0].code == 5 && codes[0].active_cells == 1,
          "deck: property codes with active cell counts");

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

    const auto rejected = grdecl_print::build_print_mesh(
        broken.string(), property.string(), "FLUIDS", options);
    check(!rejected.ok, "deck: truncated ZCORN rejected");
    check(rejected.error.find("ZCORN") != std::string::npos &&
              rejected.error.find("expected 8") != std::string::npos &&
              rejected.error.find("got 7") != std::string::npos,
          "deck: size error names keyword and numbers (" + rejected.error + ")");

    check(result.property_keyword == "SAT_ZONES",
          "deck: FLUIDS request resolved to SAT_ZONES");
    check(result.selected_cells == 1, "deck: selected cell count");
    check(result.triangles > 0, "deck: triangles generated");
    check(result.bodies == 1, "deck: one connected body");
    check(result.grid_x > 3 && result.grid_y > 3 && result.grid_z > 3,
          "deck: sampling grid dimensions");

    // Отдельный шаг по Z должен уменьшать число слоёв сэмплирования.
    auto coarse_layers = options;
    coarse_layers.layer_pitch_mm = options.pitch_mm * 4.0;
    const auto layered = grdecl_print::build_print_mesh(
        deck.string(), property.string(), "FLUIDS", coarse_layers);
    check(layered.ok && layered.grid_z < result.grid_z,
          "deck: layer_pitch_mm changes Z resolution");

    // Прогресс должен быть монотонным и доходить до 100%, отмена — прерывать сборку.
    std::vector<std::string> stages_seen;
    double last_fraction = -1.0;
    bool monotonic = true;
    options.progress = [&](const char* stage, double fraction) {
        if (stages_seen.empty() || stages_seen.back() != stage) {
            stages_seen.emplace_back(stage);
        }
        if (fraction + 1e-9 < last_fraction) monotonic = false;
        last_fraction = fraction;
        return true;
    };
    const auto progressed = grdecl_print::build_print_mesh(
        deck.string(), property.string(), "FLUIDS", options);
    check(progressed.ok && monotonic, "deck: progress is monotonic");
    check(last_fraction > 0.999, "deck: progress reaches 100%");
    for (const char* stage : {"load", "rasterize", "polygonize"}) {
        check(std::find(stages_seen.begin(), stages_seen.end(), stage) !=
                  stages_seen.end(),
              std::string("deck: progress stage ") + stage);
    }

    options.progress = [](const char*, double) { return false; };
    bool cancelled = false;
    try {
        grdecl_print::build_print_mesh(deck.string(), property.string(),
                                       "FLUIDS", options);
    } catch (const grdecl_core::Cancelled&) {
        cancelled = true;
    }
    check(cancelled, "deck: progress callback cancels the build");
    options.progress = {};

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

    // Round-trip: записанный STL читаем обратно и сравниваем с исходным мешем.
    // Эталонные STL из релиза отсутствуют, поэтому проверяем сами себя:
    // треугольники, watertight и объём не должны измениться после записи.
    grdecl_print::TriangleMesh restored;
    check(grdecl_print::read_binary_stl(stl.string(), restored),
          "deck: STL read back");
    check(restored.vertices.size() == mesh.vertices.size(),
          "deck: STL round-trip triangle count");
    bool same_vertices = restored.vertices.size() == mesh.vertices.size();
    if (same_vertices) {
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            if (restored.vertices[i] !=
                static_cast<double>(static_cast<float>(mesh.vertices[i]))) {
                same_vertices = false;
                break;
            }
        }
    }
    check(same_vertices, "deck: STL round-trip vertex coordinates");
    const auto restored_validation = grdecl_print::validate_mesh(restored);
    check(restored_validation.watertight && restored_validation.consistent_winding,
          "deck: restored STL is watertight (" + restored_validation.error + ")");
    check(std::abs(restored_validation.volume - validation.volume) <=
              1e-6 * std::max(1.0, std::abs(validation.volume)),
          "deck: STL round-trip volume");

    const fs::path obj = dir / "body.obj";
    const fs::path ply = dir / "body.ply";
    check(grdecl_print::write_obj(obj.string(), mesh) &&
              count_lines_with(obj, "f ") == result.triangles,
          "deck: OBJ exported with all triangles");
    check(grdecl_print::write_ply(ply.string(), mesh) &&
              fs::exists(ply) && fs::file_size(ply) > 100,
          "deck: binary PLY exported");

    std::cout << "[INFO] deck: " << result.triangles << " triangles, grid "
              << result.grid_x << "x" << result.grid_y << "x" << result.grid_z
              << ", volume=" << validation.volume << " mm3\n";

    fs::remove_all(dir);
}

void test_packed_cell_export() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() /
                         ("grdecl_export_test_" + std::to_string(stamp));
    fs::create_directories(dir);

    grdecl_editor::GridState state;
    state.dims = {2, 1, 1};
    state.cell_indices = {0, 1};
    state.active = {1, 1};
    auto append_cube = [&](float x0, float z0) {
        for (int corner = 0; corner < 8; ++corner) {
            state.vertices.push_back(x0 + static_cast<float>(corner & 1));
            state.vertices.push_back(static_cast<float>((corner >> 1) & 1));
            state.vertices.push_back(z0 + static_cast<float>((corner >> 2) & 1) * 5.0f);
        }
    };
    append_cube(0.0f, -5.0f);
    append_cube(10.0f, 10.0f);
    check(state.vertices.size() == 48, "packed: two 8-corner cells");

    const fs::path all_obj = dir / "all.obj";
    const fs::path visible_obj = dir / "visible.obj";
    check(ObjExporter::export_cells(all_obj.string(), state.vertices, false),
          "packed: full export written");
    const size_t all_faces = count_lines_with(all_obj, "f ");
    check(all_faces > 0, "packed: full export has faces");

    // Аналог GUI: экспортируем только ячейки, оставшиеся после правки редактором.
    grdecl_editor::MeshEditor editor;
    editor.set_grid(state);
    check(editor.clip({0.0, 0.0, 1.0, 1.0}), "packed: clip applied");
    std::vector<float> visible;
    for (size_t block = 0; block < state.vertices.size() / 24; ++block) {
        const size_t cell = state.cell_indices[block];
        if (editor.grid().active[cell] == 0) continue;
        visible.insert(visible.end(),
                       state.vertices.begin() + static_cast<ptrdiff_t>(block * 24),
                       state.vertices.begin() + static_cast<ptrdiff_t>((block + 1) * 24));
    }
    check(visible.size() == 24, "packed: one cell remains after clip");
    check(ObjExporter::export_cells(visible_obj.string(), visible, false),
          "packed: visible export written");
    check(count_lines_with(visible_obj, "f ") < all_faces,
          "packed: clipped export contains fewer faces");

    fs::remove_all(dir);
}

void test_all_active_cells() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() /
                         ("grdecl_all_cells_test_" + std::to_string(stamp));
    fs::create_directories(dir);
    const fs::path deck = dir / "two.GRDECL";
    const fs::path property = dir / "sat_zones.GRDECL";

    write_file(deck,
        "SPECGRID 2 1 1 /\n"
        "COORD\n"
        "0 0 1000 0 0 2000\n"
        "100 0 1000 100 0 2000\n"
        "200 0 1000 200 0 2000\n"
        "0 100 1000 0 100 2000\n"
        "100 100 1000 100 100 2000\n"
        "200 100 1000 200 100 2000\n"
        "/\n"
        "ZCORN\n"
        "1000 1000 1000 1000 1000 1000 1000 1000\n"
        "1100 1100 1100 1100 1100 1100 1100 1100\n"
        "/\n"
        "ACTNUM 1 1 /\n");
    write_file(property, "SAT_ZONES 5 7 /\n");

    grdecl_print::PrintOptions options;
    options.pitch_mm = 5.0;
    options.vertical_scale = 0.2;
    options.size_mm = 50.0;

    const auto only5 = grdecl_print::build_print_mesh(
        deck.string(), property.string(), "SAT_ZONES", options);
    check(only5.ok, "all: code 5 built (" + only5.error + ")");
    check(only5.selected_cells == 1, "all: code 5 selects one cell");
    check(!only5.all_cells && only5.property_keyword == "SAT_ZONES",
          "all: property mode keeps keyword");

    options.all_cells = true;
    // В режиме all_cells файл свойства не нужен: передаём пустые пути.
    const auto all = grdecl_print::build_print_mesh(
        deck.string(), std::string(), std::string(), options);
    check(all.ok, "all: all active cells built (" + all.error + ")");
    check(all.all_cells, "all: result reports all_cells");
    check(all.property_keyword.empty(), "all: property keyword is empty");
    check(all.selected_cells == 2, "all: both active cells selected");
    check(all.triangles > 0, "all: triangles generated");

    const grdecl_print::TriangleMesh mesh{all.vertices};
    const auto validation = grdecl_print::validate_mesh(mesh);
    check(validation.watertight, "all: watertight (" + validation.error + ")");
    check(validation.consistent_winding,
          "all: consistent winding (" + validation.error + ")");

    fs::remove_all(dir);
}

} // namespace

int main() {
    test_marching_tetrahedra_box();
    test_single_cell_deck();
    test_all_active_cells();
    test_packed_cell_export();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All print pipeline checks passed\n";
    return 0;
}
