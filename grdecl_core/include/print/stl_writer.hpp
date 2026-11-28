#pragma once

#include <string>

namespace grdecl_print {

struct TriangleMesh;

// Пишет бинарный STL. Возвращает false, если файл нельзя открыть.
bool write_binary_stl(const std::string& path, const TriangleMesh& mesh);

} // namespace grdecl_print
