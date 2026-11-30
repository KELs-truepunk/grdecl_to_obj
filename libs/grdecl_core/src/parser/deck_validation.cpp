#include "parser/deck_validation.hpp"

#include <limits>

namespace grdecl_core {

namespace {

bool checked_mul(std::size_t a, std::size_t b, std::size_t& out) {
    if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a) return false;
    out = a * b;
    return true;
}

bool grid_sizes(const std::vector<int>& dims, std::string& error,
                std::size_t& nx, std::size_t& ny, std::size_t& nz,
                std::size_t& total, std::size_t& coords) {
    if (dims.size() != 3) {
        error = "SPECGRID is missing (expected 3 dimensions)";
        return false;
    }
    if (dims[0] <= 0 || dims[1] <= 0 || dims[2] <= 0) {
        error = "SPECGRID has non-positive dimensions: " +
                std::to_string(dims[0]) + "x" + std::to_string(dims[1]) + "x" +
                std::to_string(dims[2]);
        return false;
    }

    nx = static_cast<std::size_t>(dims[0]);
    ny = static_cast<std::size_t>(dims[1]);
    nz = static_cast<std::size_t>(dims[2]);
    if (!checked_mul(nx, ny, total) || !checked_mul(total, nz, total)) {
        error = "SPECGRID dimensions are too large: " +
                std::to_string(dims[0]) + "x" + std::to_string(dims[1]) + "x" +
                std::to_string(dims[2]);
        return false;
    }

    std::size_t pillars = 0;
    if (!checked_mul(nx + 1, ny + 1, pillars) ||
        !checked_mul(pillars, 6, coords)) {
        error = "COORD size overflows for SPECGRID " +
                std::to_string(dims[0]) + "x" + std::to_string(dims[1]) + "x" +
                std::to_string(dims[2]);
        return false;
    }
    return true;
}

std::string dims_text(const std::vector<int>& dims) {
    return std::to_string(dims[0]) + "x" + std::to_string(dims[1]) + "x" +
           std::to_string(dims[2]);
}

} // namespace

bool validate_deck_sizes(const std::vector<int>& dims,
                         const DeckArraySizes& actual,
                         std::string& error) {
    error.clear();
    std::size_t nx = 0, ny = 0, nz = 0, total = 0, expected_coords = 0;
    if (!grid_sizes(dims, error, nx, ny, nz, total, expected_coords)) {
        return false;
    }

    std::size_t expected_zcorn = 0;
    if (!checked_mul(total, 8, expected_zcorn)) {
        error = "ZCORN size overflows for SPECGRID " + dims_text(dims);
        return false;
    }

    struct Expected {
        const char* name;
        std::size_t expected;
        std::size_t actual;
        bool optional;
    };
    const Expected arrays[] = {
        {"COORD", expected_coords, actual.coords, false},
        {"ZCORN", expected_zcorn, actual.zcorn, false},
        {"ACTNUM", total, actual.actnum, true},
    };
    for (const auto& item : arrays) {
        if (item.optional && item.actual == 0) continue;
        if (item.actual != item.expected) {
            error = std::string(item.name) + ": expected " +
                    std::to_string(item.expected) + " values for SPECGRID " +
                    dims_text(dims) + ", got " + std::to_string(item.actual);
            return false;
        }
    }
    return true;
}

bool validate_property_size(const std::vector<int>& dims,
                            std::size_t actual,
                            const std::string& keyword,
                            const std::string& property_path,
                            std::string& error) {
    error.clear();
    std::size_t nx = 0, ny = 0, nz = 0, total = 0, coords = 0;
    if (!grid_sizes(dims, error, nx, ny, nz, total, coords)) {
        return false;
    }
    if (actual != total) {
        error = keyword + " in " + property_path + ": expected " +
                std::to_string(total) + " values for SPECGRID " + dims_text(dims) +
                ", got " + std::to_string(actual);
        return false;
    }
    return true;
}

} // namespace grdecl_core
