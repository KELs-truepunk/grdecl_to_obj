#pragma once

#include <string>

namespace grdecl_print {

struct TriangleMesh;

// Пишет бинарный STL. Возвращает false, если файл нельзя открыть.
bool write_binary_stl(const std::string& path, const TriangleMesh& mesh);

// Читает бинарный STL обратно (нормали игнорируются). Используется для
// round-trip проверки: записанный меш должен совпадать с исходным с точностью
// до float, сохраняя watertight и объём. Возвращает false для усечённых файлов.
bool read_binary_stl(const std::string& path, TriangleMesh& mesh);

} // namespace grdecl_print
