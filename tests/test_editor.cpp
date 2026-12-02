#include <cmath>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "editor/mesh_editor.hpp"
#include "print/marching_tetrahedra.hpp"

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

grdecl_editor::GridState make_grid() {
    grdecl_editor::GridState state;
    state.dims = {2, 1, 1};
    for (int cell = 0; cell < 2; ++cell) {
        const float x0 = static_cast<float>(cell * 10);
        const float x1 = x0 + 10.0f;
        const float corners[8][3] = {
            {x0, 0, 0}, {x1, 0, 0}, {x1, 10, 0}, {x0, 10, 0},
            {x0, 0, -1}, {x1, 0, -1}, {x1, 10, -1}, {x0, 10, -1}
        };
        for (const auto& p : corners) {
            state.vertices.push_back(p[0]);
            state.vertices.push_back(p[1]);
            state.vertices.push_back(p[2]);
        }
        state.scalars.push_back(0.0f);
        state.active.push_back(1);
        state.cell_indices.push_back(static_cast<size_t>(cell));
    }
    return state;
}

grdecl_editor::PrintState make_two_boxes() {
    // Поля отступа по всем сторонам, иначе поверхность будет открыта на границе сетки.
    constexpr int nx = 16, ny = 8, nz = 8;
    std::vector<uint8_t> occupancy(nx * ny * nz, 0);
    auto fill = [&](int x0, int x1) {
        for (int z = 2; z < 6; ++z) {
            for (int y = 2; y < 6; ++y) {
                for (int x = x0; x < x1; ++x) {
                    occupancy[(z * ny + y) * nx + x] = 1;
                }
            }
        }
    };
    fill(3, 6);
    fill(10, 13);

    const auto mesh = grdecl_print::polygonize(occupancy, nx, ny, nz, 1, 1, 1);
    const auto validation = grdecl_print::validate_mesh(mesh);
    check(validation.watertight, "print: source mesh watertight (" + validation.error + ")");
    return {mesh.vertices};
}

void test_grid_editor() {
    grdecl_editor::MeshEditor editor;
    editor.set_grid(make_grid());

    check(editor.kind() == grdecl_editor::MeshEditor::Kind::Grid,
          "grid: kind");
    check(editor.translate(0.0, 0.0, 5.0), "grid: translate");
    check(std::abs(editor.grid().vertices[2] - 5.0f) < 1e-5f,
          "grid: translated z");
    check(editor.undo(), "grid: undo");
    check(std::abs(editor.grid().vertices[2]) < 1e-5f,
          "grid: undo restored z");
    check(editor.redo(), "grid: redo");
    check(std::abs(editor.grid().vertices[2] - 5.0f) < 1e-5f,
          "grid: redo reapplied z");
    editor.reset();
    check(std::abs(editor.grid().vertices[2]) < 1e-5f,
          "grid: reset restored initial z");

    // Оставляем только ячейки слева от плоскости x = 15.
    check(editor.clip({1.0, 0.0, 0.0, 14.9}), "grid: clip");
    check(editor.grid().active[0] == 1 && editor.grid().active[1] == 0,
          "grid: clip deactivated right cell");

    editor.reset();

    grdecl_editor::MeshEditor components;
    auto three = make_grid();
    three.dims = {3, 1, 1};
    for (int cell = 2; cell < 3; ++cell) {
        for (int v = 0; v < 8; ++v) {
            three.vertices.push_back(three.vertices[v * 3 + 0] + 20.0f);
            three.vertices.push_back(three.vertices[v * 3 + 1]);
            three.vertices.push_back(three.vertices[v * 3 + 2]);
        }
        three.scalars.push_back(0.0f);
        three.active.push_back(1);
        three.cell_indices.push_back(2);
    }
    three.active[1] = 0; // Две отдельные связные части.
    components.set_grid(three);
    check(components.keep_largest_component(), "grid: keep largest");
    check(components.grid().active[0] == 1 && components.grid().active[2] == 0,
          "grid: largest component kept");
    check(components.undo() && components.grid().active[2] == 1,
          "grid: undo of component removal");
}

void test_print_editor() {
    auto boxes = make_two_boxes();
    const size_t initial_triangles = boxes.triangles.size() / 9;
    check(initial_triangles > 0, "print: source mesh has triangles");

    grdecl_editor::MeshEditor editor;
    editor.set_print(boxes);

    check(editor.keep_largest_component(), "print: keep largest body");
    check(editor.print().triangles.size() / 9 < initial_triangles,
          "print: second box removed");
    check(editor.undo() && editor.print().triangles.size() / 9 == initial_triangles,
          "print: undo restored both boxes");
    check(editor.redo() && editor.print().triangles.size() / 9 < initial_triangles,
          "print: redo removed second box");
    editor.reset();

    check(editor.place_on_table(), "print: place on table");
    double min_z = 1e30;
    for (size_t i = 2; i < editor.print().triangles.size(); i += 3) {
        min_z = std::min(min_z, editor.print().triangles[i]);
    }
    check(std::abs(min_z) < 1e-6, "print: min z is zero");

    check(editor.center_xy(), "print: center XY");
    double min_x = 1e30, max_x = -1e30;
    for (size_t i = 0; i < editor.print().triangles.size(); i += 3) {
        min_x = std::min(min_x, editor.print().triangles[i]);
        max_x = std::max(max_x, editor.print().triangles[i]);
    }
    check(std::abs(min_x + max_x) < 1e-6, "print: centered around x=0");

    check(editor.rotate(2, 90.0), "print: rotate around Z");
    check(editor.scale(0.5, 0.5, 0.5), "print: scale");
    check(editor.undo() && editor.undo(), "print: undo rotate and scale");

    const size_t before_clip = editor.print().triangles.size() / 9;
    check(editor.clip({0.0, 0.0, 1.0, 1.0}), "print: clip by z <= 1.0");
    const grdecl_print::TriangleMesh clipped{editor.print().triangles};
    const auto validation = grdecl_print::validate_mesh(clipped);
    check(!clipped.vertices.empty() && clipped.vertices.size() / 9 < before_clip,
          "print: clip removed part of the mesh");
    check(validation.watertight,
          "print: clipped surface is watertight (" + validation.error + ")");
    check(validation.consistent_winding,
          "print: clipped surface winding (" + validation.error + ")");
}

void test_print_smoothing() {
    auto boxes = make_two_boxes();
    grdecl_editor::MeshEditor editor;
    editor.set_print(boxes);

    const std::vector<double> before = editor.print().triangles;
    const grdecl_print::TriangleMesh before_mesh{before};
    const auto before_validation = grdecl_print::validate_mesh(before_mesh);
    check(before_validation.watertight, "smooth: source is watertight");

    check(editor.smooth(3, 0.5), "smooth: applied");
    const std::vector<double>& after = editor.print().triangles;
    check(after.size() == before.size(), "smooth: triangle count preserved");

    double max_shift = 0.0;
    for (size_t i = 0; i < before.size(); ++i) {
        max_shift = std::max(max_shift, std::abs(before[i] - after[i]));
    }
    check(max_shift > 1e-6, "smooth: vertices moved");

    const grdecl_print::TriangleMesh after_mesh{after};
    const auto after_validation = grdecl_print::validate_mesh(after_mesh);
    check(after_validation.watertight,
          "smooth: still watertight (" + after_validation.error + ")");
    check(after_validation.consistent_winding,
          "smooth: winding preserved (" + after_validation.error + ")");
    check(std::abs(after_validation.volume - before_validation.volume) <
              0.1 * std::abs(before_validation.volume),
          "smooth: volume changed less than 10%");

    check(editor.undo(), "smooth: undo");
    check(editor.print().triangles == before, "smooth: undo restored coordinates");
}

} // namespace

int main() {
    test_grid_editor();
    test_print_editor();
    test_print_smoothing();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All editor checks passed\n";
    return 0;
}
