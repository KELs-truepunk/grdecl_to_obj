#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/progress.hpp"

namespace grdecl_print {

struct PrintOptions {
    int code = 5;
    // Печатать все активные ячейки (ACTNUM), не фильтруя по коду свойства.
    // В этом режиме property_path/keyword могут быть пустыми.
    bool all_cells = false;
    // Самая длинная горизонтальная размерность готовой модели, мм.
    double size_mm = 140.0;
    double vertical_scale = 1.0;
    // Шаг дискретизации по X/Y и Z соответственно, мм.
    double pitch_mm = 0.25;
    double layer_pitch_mm = 0.0; // 0 — использовать pitch_mm.
    // Оставить только самое большое связное тело.
    bool largest_body_only = false;
    // Необязательный прогресс/отмена; вызывается из рабочего потока.
    grdecl_core::ProgressCallback progress;
};

struct PropertyCode {
    int code = 0;
    size_t total_cells = 0;
    size_t active_cells = 0;
};

struct PrintResult {
    bool ok = false;
    std::string error;
    // Фактически использованное свойство (FLUIDS, SAT_ZONES и т.д.).
    // Пусто в режиме all_cells.
    std::string property_keyword;
    bool all_cells = false;
    size_t selected_cells = 0;
    size_t grid_x = 0;
    size_t grid_y = 0;
    size_t grid_z = 0;
    size_t sampled_voxels = 0;
    size_t bodies = 0;
    size_t triangles = 0;
    // Треугольники подряд: 9 чисел (x,y,z × 3) на треугольник, миллиметры.
    std::vector<double> vertices;
};

// Ищет файл свойства рядом с deck: <deck_dir>/paramaters, затем parameters.
// Возвращает путь к файлу, в котором есть keyword, или пустую строку.
std::string find_property_file(const std::string& deck_path,
                               const std::string& keyword);

// Какие из поддерживаемых keyword реально есть в файле свойства.
std::vector<std::string> find_property_keywords(const std::string& property_path);

// Список кодов свойства с числом всего и активных ячеек (активность из ACTNUM deck).
std::vector<PropertyCode> list_property_codes(
    const std::string& deck_path,
    const std::string& property_path,
    const std::string& keyword,
    const grdecl_core::ProgressCallback& progress = {});

PrintResult build_print_mesh(const std::string& deck_path,
                             const std::string& property_path,
                             const std::string& keyword,
                             const PrintOptions& options);

} // namespace grdecl_print
