#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace grdecl_print {

struct TriangleMesh {
    // По 9 doubles на треугольник: x,y,z первого, второго и третьего вершин.
    std::vector<double> vertices;
};

// Полигонизация бинарной маски в замкнутую поверхность. Уровень 0.55 соответствует
// эталону petrel_to_stl.py и уводит поверхность от седловинных точек.
TriangleMesh polygonize(const std::vector<uint8_t>& occupancy,
                        size_t nx, size_t ny, size_t nz,
                        double sx, double sy, double sz,
                        double level = 0.55);

struct MeshValidation {
    bool watertight = false;
    bool consistent_winding = false;
    double volume = 0.0;
    std::string error;
};

MeshValidation validate_mesh(const TriangleMesh& mesh);
double signed_volume(const TriangleMesh& mesh);
void flip_winding(TriangleMesh& mesh);

} // namespace grdecl_print
