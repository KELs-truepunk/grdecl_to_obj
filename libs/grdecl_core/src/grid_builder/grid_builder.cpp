#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include "grid_builder/grid_builder.hpp"

// Точка сетки и вертикальный пиллар, соединяющий верхнюю и нижнюю границы.
struct Point3D {float x, y, z;};
struct Pillar {Point3D top; Point3D bot;};

// Для построения реальной сетки нужны оба исходных массива: COORD и ZCORN.
static bool is_data_empty(const std::vector<float>& coords, const std::vector<float>& zcorn) {
    return coords.empty() || zcorn.empty();
}

// В COORD для каждого пиллара подряд хранятся координаты его верхнего и нижнего концов.
static Pillar get_pillar(int pi, int pj, int nx_plus_1, const std::vector<float>& coords) {
    int index = (pj * nx_plus_1 + pi) * 6;
    return {
        {coords[index + 0], coords[index + 1], coords[index + 2]},
        {coords[index + 3], coords[index + 4], coords[index + 5]}
    };
}

// ZCORN хранится в узлах удвоенной сетки (2*NX, 2*NY, 2*NZ), i меняется быстрее всего.
static size_t zcorn_index(int i, int j, int k,
                          int dx, int dy, int dz,
                          int nx, int ny) {
    const size_t nx2 = 2 * static_cast<size_t>(nx);
    const size_t ny2 = 2 * static_cast<size_t>(ny);
    return (static_cast<size_t>(2 * k + dz) * ny2
          + static_cast<size_t>(2 * j + dy)) * nx2
          + static_cast<size_t>(2 * i + dx);
}

// Находим точку на пилларе с заданной глубиной, линейно интерполируя X и Y.
// В Z-координату пишем -depth: так модель совпадает с Petrel и petrel_to_stl.py.
static Point3D interpolate_pillar_at_depth(const Pillar& pillar, float depth) {
    float dz = pillar.bot.z - pillar.top.z;
    float x = pillar.top.x;
    float y = pillar.top.y;

    // У почти горизонтального пиллара X и Y не меняются вместе с глубиной.
    if (std::abs(dz) >= 1e-5f) {
        float t = (depth - pillar.top.z) / dz;
        // Если глубина выходит за пределы пиллара, используем ближайший его конец.
        t = std::max(0.0f, std::min(1.0f, t));
        x = pillar.top.x + t * (pillar.bot.x - pillar.top.x);
        y = pillar.top.y + t * (pillar.bot.y - pillar.top.y);
    }

    return {x, y, -depth};
}

// Создаём простую регулярную сетку, когда во входных данных нет COORD или ZCORN.
static void generate_dummy_grid(int nx, int ny, int nz, std::vector<float>& vertices, std::vector<float>& scalars) {
    int total_cells = nx * ny * nz;
    vertices.reserve(total_cells * 24);
    scalars.reserve(total_cells);
    // Каждую ячейку записываем восемью углами; координаты заданы в фиксированном масштабе.
    for (int k = 0; k < nz; ++k) {
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                float x0 = i * 20.0f, x1 = (i + 1) * 20.0f;
                float y0 = j * 20.0f, y1 = (j + 1) * 20.0f;
                float z0 = -k * 10.0f, z1 = -(k + 1) * 10.0f;
                float cell_pts[8][3] = {
                    {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
                    {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}
                };
                for (int v = 0; v < 8; ++v) {
                    vertices.push_back(cell_pts[v][0]);
                    vertices.push_back(cell_pts[v][1]);
                    vertices.push_back(cell_pts[v][2]);
                }
                scalars.push_back(0.0f); // Для заглушки нет исходного значения скаляра.
            }
        }
    }
}

// Собираем ячейки по COORD и ZCORN, а для активных ячеек сохраняем значение FLUIDS.
static void generate_grid(int nx, int ny, int nz, 
                        std::vector<float>& vertices,    
                        std::vector<float>& scalars,
                        const std::vector<float>& coords,
                        const std::vector<float>& zcorn,
                        const std::vector<float>& actnum,
                        const std::vector<float>& fluids) 
{    
    int nx_plus_1 = nx + 1;
    int total_cells = nx * ny * nz;
    vertices.reserve(total_cells * 24);
    scalars.reserve(total_cells); // По одному скаляру на каждую добавленную ячейку.

    // Проверяем размеры исходных массивов до обращения к ним.
    const size_t expected_coords = 6ull * nx_plus_1 * (ny + 1);
    const size_t expected_zcorn = 8ull * nx * ny * nz;
    if (coords.size() < expected_coords) {
        std::cerr << "[GridBuilder] COORD is too short: " << coords.size()
                  << " < " << expected_coords << std::endl;
        return;
    }
    if (zcorn.size() < expected_zcorn) {
        std::cerr << "[GridBuilder] ZCORN is too short: " << zcorn.size()
                  << " < " << expected_zcorn << std::endl;
        return;
    }

    for (int k = 0; k < nz; ++k) {
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                
                // Индекс ячейки одинаково используется для ACTNUM, ZCORN и FLUIDS.
                int cell_idx = (k * ny + j) * nx + i;
                
                // Неактивные ячейки не попадают в результирующую сетку.
                if (!actnum.empty() && cell_idx < actnum.size()) {
                    if (actnum[cell_idx] < 0.5f) continue; 
                }

                // Если FLUIDS отсутствует или короче сетки, используем нулевое значение.
                if (!fluids.empty() && cell_idx < fluids.size()) {
                    scalars.push_back(fluids[cell_idx]);
                } else {
                    scalars.push_back(0.0f);
                }

                // Углы ячейки обходятся по периметру: четыре сверху, затем четыре снизу.
                Pillar p00 = get_pillar(i,     j,     nx_plus_1, coords);
                Pillar p10 = get_pillar(i + 1, j,     nx_plus_1, coords);
                Pillar p11 = get_pillar(i + 1, j + 1, nx_plus_1, coords);
                Pillar p01 = get_pillar(i,     j + 1, nx_plus_1, coords);
                const Pillar* pillars[4] = {&p00, &p10, &p11, &p01};

                // Порядок вершин совпадает с vtkHexahedron: верхний периметр, затем нижний.
                static const int dx[8] = {0, 1, 1, 0, 0, 1, 1, 0};
                static const int dy[8] = {0, 0, 1, 1, 0, 0, 1, 1};
                static const int dz[8] = {0, 0, 0, 0, 1, 1, 1, 1};

                Point3D v[8];
                for (int corner = 0; corner < 8; ++corner) {
                    const size_t idx = zcorn_index(
                        i, j, k, dx[corner], dy[corner], dz[corner], nx, ny);
                    v[corner] = interpolate_pillar_at_depth(*pillars[corner % 4], zcorn[idx]);
                }

                // Координаты хранятся подряд в формате x, y, z для каждой вершины.
                for (int idx = 0; idx < 8; ++idx) {
                    vertices.push_back(v[idx].x);
                    vertices.push_back(v[idx].y);
                    vertices.push_back(v[idx].z);
                }
            }
        }
    }
}

// Проверяем входные размеры, выбираем способ построения и при необходимости масштабируем глубину.
MeshData GridBuilder::build_mesh_grid(
    const std::vector<int>& dims,
    const std::vector<float>& coords,
    const std::vector<float>& zcorn,
    const std::vector<float>& actnum, 
    const std::vector<float>& fluids, 
    float z_scale                     
){
    MeshData result;
    // Без трёх размеров сетки построить нечего.
    if (dims.size() < 3) return result;
    int nx = dims[0], ny = dims[1], nz = dims[2];
    
    if (is_data_empty(coords, zcorn)) {
        std::cout << "[GridBuilder] COORD or ZCORN is empty. Using dummy grid." << std::endl;
        generate_dummy_grid(nx, ny, nz, result.vertices, result.scalars);
    } else {
        generate_grid(nx, ny, nz, result.vertices, result.scalars, coords, zcorn, actnum, fluids);
    }

    // Масштаб применяется только к координате Z каждой вершины.
    if (z_scale != 1.0f) {
        for (size_t i = 2; i < result.vertices.size(); i += 3) {
            result.vertices[i] *= z_scale;
        }
    }
    
    std::cout << "[GridBuilder] Built mesh: " << nx << "x" << ny << "x" << nz 
              << " (Vertices: " << result.vertices.size() / 3 << ")" << std::endl;
    return result;
}