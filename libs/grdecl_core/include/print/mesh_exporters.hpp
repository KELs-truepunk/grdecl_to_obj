#pragma once

#include <string>

namespace grdecl_print {

struct TriangleMesh;

// Экспорт печатного triangle-меша (9 doubles на треугольник) в OBJ/PLY.
bool write_obj(const std::string& path, const TriangleMesh& mesh);
bool write_ply(const std::string& path, const TriangleMesh& mesh,
               bool binary = true);

} // namespace grdecl_print
