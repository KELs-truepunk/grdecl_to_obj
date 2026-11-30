#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace grdecl_core {

struct DeckArraySizes {
    std::size_t coords = 0;
    std::size_t zcorn = 0;
    // 0 означает «ACTNUM отсутствует» — для обычной сетки это допустимо
    // (все ячейки считаются активными).
    std::size_t actnum = 0;
};

// Проверяет длины массивов против SPECGRID:
//   COORD  = 6 * (NX+1) * (NY+1)
//   ZCORN  = 8 * NX * NY * NZ
//   ACTNUM = NX * NY * NZ (если keyword есть)
// При несовпадении возвращает false и заполняет error точными числами.
bool validate_deck_sizes(const std::vector<int>& dims,
                         const DeckArraySizes& actual,
                         std::string& error);

// Проверяет длину массива свойства (FLUIDS/SAT_ZONES/...) — NX*NY*NZ значений.
bool validate_property_size(const std::vector<int>& dims,
                            std::size_t actual,
                            const std::string& keyword,
                            const std::string& property_path,
                            std::string& error);

} // namespace grdecl_core
