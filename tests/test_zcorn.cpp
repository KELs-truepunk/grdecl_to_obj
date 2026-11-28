#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "grid_builder/grid_builder.hpp"
#include "parser/parser.hpp"

#ifndef GRDECL_SOURCE_DIR
#define GRDECL_SOURCE_DIR "."
#endif

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

void check_near(float actual, float expected, float tolerance,
                const std::string& message) {
    if (std::abs(actual - expected) > tolerance) {
        std::cerr << "[FAIL] " << message << ": actual=" << actual
                  << ", expected=" << expected << '\n';
        ++failures;
    }
}

std::vector<float> make_coords(int nx, int ny) {
    std::vector<float> coords;
    coords.reserve(static_cast<size_t>(nx + 1) * (ny + 1) * 6);
    for (int pj = 0; pj <= ny; ++pj) {
        for (int pi = 0; pi <= nx; ++pi) {
            const float x = static_cast<float>(pi) * 10.0f;
            const float y = static_cast<float>(pj) * 10.0f;
            coords.insert(coords.end(), {x, y, 0.0f, x, y, 10.0f});
        }
    }
    return coords;
}

void test_single_cell() {
    const std::vector<int> dims{1, 1, 1};
    const auto coords = make_coords(1, 1);
    const std::vector<float> zcorn{0, 1, 2, 3, 4, 5, 6, 7};

    const auto mesh = GridBuilder::build_mesh_grid(dims, coords, zcorn);
    check(mesh.vertices.size() == 24, "1x1x1: vertex count");
    if (mesh.vertices.size() != 24) return;

    // Порядок vtkHexahedron: верх (0,0), (1,0), (1,1), (0,1), затем низ.
    const int expected_zcorn[8] = {0, 1, 3, 2, 4, 5, 7, 6};
    for (int corner = 0; corner < 8; ++corner) {
        check_near(mesh.vertices[corner * 3 + 2],
                   -static_cast<float>(expected_zcorn[corner]), 1e-5f,
                   "1x1x1: z of corner " + std::to_string(corner));
    }
}

void test_two_cells_x() {
    const std::vector<int> dims{2, 1, 1};
    const auto coords = make_coords(2, 1);

    std::vector<float> zcorn(16);
    for (int i = 0; i < 16; ++i) zcorn[i] = static_cast<float>(i);

    const auto mesh = GridBuilder::build_mesh_grid(dims, coords, zcorn);
    check(mesh.vertices.size() == 48, "2x1x1: vertex count");
    if (mesh.vertices.size() != 48) return;

    // Ожидаемый индекс ZCORN для каждой выходной вершины, по ячейкам.
    const int expected_zcorn[2][8] = {
        {0, 1, 5, 4, 8, 9, 13, 12},
        {2, 3, 7, 6, 10, 11, 15, 14}
    };
    for (int cell = 0; cell < 2; ++cell) {
        for (int corner = 0; corner < 8; ++corner) {
            const size_t offset = static_cast<size_t>(cell) * 24 + corner * 3 + 2;
            check_near(mesh.vertices[offset],
                       -static_cast<float>(expected_zcorn[cell][corner]), 1e-5f,
                       "2x1x1: z of cell " + std::to_string(cell)
                           + " corner " + std::to_string(corner));
        }
    }
}

void test_ach_top_zcorn_matches_coord() {
    const std::filesystem::path deck =
        std::filesystem::path(GRDECL_SOURCE_DIR) / "ach" / "ach.GRDECL";
    if (!std::filesystem::exists(deck)) {
        std::cout << "[SKIP] " << deck << " not found\n";
        return;
    }

    Parser parser(deck.string());
    if (!parser.load()) {
        check(false, "ach: parser.load()");
        return;
    }

    const auto dims = parser.get_specgrid();
    check(dims.size() == 3, "ach: SPECGRID");
    if (dims.size() != 3) return;

    const int nx = dims[0];
    const int ny = dims[1];
    const int nz = dims[2];
    const auto coords = parser.parse_keyword("COORD");
    const auto zcorn = parser.parse_keyword("ZCORN");

    const size_t expected_coords = static_cast<size_t>(6) * (nx + 1) * (ny + 1);
    const size_t expected_zcorn = static_cast<size_t>(8) * nx * ny * nz;
    check(coords.size() == expected_coords, "ach: COORD size");
    check(zcorn.size() == expected_zcorn, "ach: ZCORN size");
    if (coords.size() != expected_coords || zcorn.size() != expected_zcorn) return;

    // Контрольные пиллары из TODO.md. Верх ZCORN верхнего слоя должен совпадать
    // с верхом пиллара из COORD с точностью до округления исходных данных.
    const int samples[][2] = {
        {0, 0}, {10, 10}, {20, 20}, {50, 30}, {100, 100}
    };

    int old_bug_detected = 0;
    for (const auto& sample : samples) {
        const int pi = sample[0];
        const int pj = sample[1];
        if (pi > nx || pj > ny) continue;

        const size_t coord_idx =
            (static_cast<size_t>(pj) * (nx + 1) + pi) * 6 + 2;
        const size_t new_idx =
            static_cast<size_t>(2 * pj) * (2 * nx) + 2 * pi;
        const size_t old_idx = (static_cast<size_t>(pj) * nx + pi) * 8;

        const float coord_top = coords[coord_idx];
        const float new_top = zcorn[new_idx];
        const float old_top = zcorn[old_idx];

        check_near(new_top, coord_top, 1e-2f,
                   "ach: new ZCORN index for pillar ("
                       + std::to_string(pi) + ", " + std::to_string(pj) + ")");

        if (std::abs(old_top - coord_top) > 1.0f) {
            ++old_bug_detected;
        }

        std::cout << std::setprecision(9)
                  << "[INFO] ach pillar (" << pi << ", " << pj << "): "
                  << "COORD=" << coord_top
                  << ", new=" << new_top
                  << ", old=" << old_top << '\n';
    }

    // Если вернуть старую индексацию cell_idx * 8, хотя бы один контрольный
    // пиллар должен дать заметно неверную глубину.
    check(old_bug_detected > 0,
          "ach: old cell_idx * 8 indexing must differ from COORD");

    // Полная сборка сетки: проверяем, что цикл по всем ячейкам не падает
    // и что неактивные ячейки действительно пропускаются.
    const auto actnum = parser.parse_keyword("ACTNUM");
    if (!actnum.empty()) {
        const size_t active = static_cast<size_t>(std::count_if(
            actnum.begin(), actnum.end(),
            [](float value) { return value >= 0.5f; }));

        const auto mesh = GridBuilder::build_mesh_grid(dims, coords, zcorn, actnum);
        check(mesh.vertices.size() == active * 24,
              "ach: full mesh vertex count");

        std::cout << "[INFO] ach: built " << mesh.vertices.size() / 24
                  << " active cells (of " << actnum.size() << ")\n";
    }
}

} // namespace

int main() {
    test_single_cell();
    test_two_cells_x();
    test_ach_top_zcorn_matches_coord();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All ZCORN checks passed\n";
    return 0;
}
