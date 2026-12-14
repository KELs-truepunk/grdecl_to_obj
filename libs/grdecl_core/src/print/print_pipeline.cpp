#include "print/print_pipeline.hpp"

#include "parser/deck_validation.hpp"
#include "parser/parser.hpp"
#include "print/marching_tetrahedra.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace grdecl_print {

namespace {

constexpr size_t kMaxVoxels = 80'000'000;

// Стадии основного пайплайна: каждая занимает свой диапазон [0, 1].
void report(const grdecl_core::ProgressCallback& progress,
            const char* stage, double lo, double hi, double fraction) {
    if (!progress) return;
    const double clamped = std::max(0.0, std::min(1.0, fraction));
    if (!progress(stage, lo + (hi - lo) * clamped)) {
        throw grdecl_core::Cancelled();
    }
}

// Разные попытки разбора keyword могут начинаться с нуля — не даём индикатору
// откатываться назад.
grdecl_core::ProgressCallback make_monotonic(
    const grdecl_core::ProgressCallback& callback) {
    if (!callback) return {};
    // polygonize звонит callback из нескольких потоков — защищаем last мьютексом.
    auto last = std::make_shared<double>(-1.0);
    auto mutex = std::make_shared<std::mutex>();
    return [callback, last, mutex](const char* stage, double fraction) {
        std::lock_guard<std::mutex> lock(*mutex);
        if (fraction < *last) fraction = *last;
        *last = fraction;
        return callback(stage, fraction);
    };
}

struct Point3 {
    double x = 0.0, y = 0.0, z = 0.0;
};

struct Cell {
    std::array<Point3, 8> p;
};

size_t zcorn_index(int i, int j, int k, int dx, int dy, int dz,
                   int nx, int ny) {
    const size_t nx2 = 2u * static_cast<size_t>(nx);
    const size_t ny2 = 2u * static_cast<size_t>(ny);
    return (static_cast<size_t>(2 * k + dz) * ny2 +
            static_cast<size_t>(2 * j + dy)) * nx2 +
           static_cast<size_t>(2 * i + dx);
}

// Petrel экспортирует это свойство и как FLUIDS, и как SAT_ZONES/SATNUM.
const char* const kPropertyKeywords[] = {"FLUIDS", "SAT_ZONES", "SATNUM", "PORO"};

std::string find_keyword(const fs::path& path, const std::string& preferred) {
    Parser parser(path.string());
    if (!parser.load()) return {};
    std::vector<std::string> candidates{preferred};
    for (const char* keyword : kPropertyKeywords) {
        if (std::string(keyword) != preferred) candidates.emplace_back(keyword);
    }
    for (const std::string& keyword : candidates) {
        if (parser.has_keyword(keyword)) return keyword;
    }
    return {};
}

std::string lower_copy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

bool build_cells(const std::vector<int>& dims,
                 const std::vector<float>& coords,
                 const std::vector<float>& zcorn,
                 const std::vector<float>& actnum,
                 const std::vector<float>& categories,
                 bool all_cells,
                 int code,
                 std::vector<Cell>& cells,
                 const grdecl_core::ProgressCallback& progress = {}) {
    const int nx = dims[0], ny = dims[1], nz = dims[2];
    const size_t total = static_cast<size_t>(nx) * ny * nz;
    const size_t need_coords = 6ull * (nx + 1) * (ny + 1);
    const size_t need_zcorn = 8ull * total;

    if (coords.size() < need_coords || zcorn.size() < need_zcorn ||
        actnum.size() < total ||
        (!all_cells && categories.size() < total)) {
        return false;
    }

    cells.clear();
    for (size_t idx = 0; idx < total; ++idx) {
        if (progress && (idx % 65536 == 0)) {
            report(progress, "select", 0.30, 0.40,
                   static_cast<double>(idx) / static_cast<double>(total));
        }
        if (actnum[idx] < 0.5f) continue;
        if (!all_cells && categories[idx] != static_cast<float>(code)) continue;

        const int k = static_cast<int>(idx / (static_cast<size_t>(nx) * ny));
        const int rem = static_cast<int>(idx % (static_cast<size_t>(nx) * ny));
        const int j = rem / nx;
        const int i = rem % nx;

        Cell cell;
        for (int corner = 0; corner < 8; ++corner) {
            const int dz = corner / 4;
            const int local = corner % 4;
            // Как в petrel_to_stl.py: dy, dx = divmod(local, 2).
            const int dx = local & 1;
            const int dy = local >> 1;

            const size_t depth_idx =
                zcorn_index(i, j, k, dx, dy, dz, nx, ny);
            const double depth = zcorn[depth_idx];

            const size_t pillar =
                (static_cast<size_t>(j + dy) * (nx + 1) + (i + dx)) * 6;
            const double top_x = coords[pillar + 0];
            const double top_y = coords[pillar + 1];
            const double top_z = coords[pillar + 2];
            const double bot_x = coords[pillar + 3];
            const double bot_y = coords[pillar + 4];
            const double bot_z = coords[pillar + 5];

            const double vector_z = bot_z - top_z;
            const double fraction = std::abs(vector_z) > 1e-12
                                        ? (depth - top_z) / vector_z
                                        : 0.0;
            cell.p[corner] = {
                top_x + fraction * (bot_x - top_x),
                top_y + fraction * (bot_y - top_y),
                -depth
            };
        }
        cells.push_back(cell);
    }
    report(progress, "select", 0.30, 0.40, 1.0);
    return true;
}

void rasterize(const std::vector<Cell>& cells,
               std::vector<uint8_t>& occupancy,
               size_t nx, size_t ny, size_t nz,
               const grdecl_core::ProgressCallback& progress = {}) {
    constexpr int tet[6][4] = {
        {0, 1, 3, 7}, {0, 1, 5, 7}, {0, 2, 3, 7},
        {0, 2, 6, 7}, {0, 4, 5, 7}, {0, 4, 6, 7}
    };
    constexpr double kEpsilon = 1e-8;
    const size_t layer = nx * ny;

    auto crossings = [&](const Point3& a, const Point3& b, const Point3& c,
                         const Point3& d,
                         size_t& x0, size_t& x1, size_t& y0, size_t& y1,
                         size_t& z0, size_t& z1) {
        x0 = static_cast<size_t>(std::max(0.0, std::ceil(
            std::min({a.x, b.x, c.x, d.x}))));
        y0 = static_cast<size_t>(std::max(0.0, std::ceil(
            std::min({a.y, b.y, c.y, d.y}))));
        z0 = static_cast<size_t>(std::max(0.0, std::ceil(
            std::min({a.z, b.z, c.z, d.z}))));
        x1 = static_cast<size_t>(std::min(static_cast<double>(nx),
            std::floor(std::max({a.x, b.x, c.x, d.x})) + 1.0));
        y1 = static_cast<size_t>(std::min(static_cast<double>(ny),
            std::floor(std::max({a.y, b.y, c.y, d.y})) + 1.0));
        z1 = static_cast<size_t>(std::min(static_cast<double>(nz),
            std::floor(std::max({a.z, b.z, c.z, d.z})) + 1.0));
        return x0 < x1 && y0 < y1 && z0 < z1;
    };

    const size_t report_step = std::max<size_t>(1, cells.size() / 1000);
    for (size_t cell_index = 0; cell_index < cells.size(); ++cell_index) {
        const Cell& cell = cells[cell_index];
        if (progress && (cell_index % report_step == 0)) {
            report(progress, "rasterize", 0.40, 0.75,
                   static_cast<double>(cell_index) / cells.size());
        }
        for (const auto& indices : tet) {
            const Point3& a = cell.p[indices[0]];
            const Point3& b = cell.p[indices[1]];
            const Point3& c = cell.p[indices[2]];
            const Point3& d = cell.p[indices[3]];

            size_t x0, x1, y0, y1, z0, z1;
            if (!crossings(a, b, c, d, x0, x1, y0, y1, z0, z1)) continue;

            const Point3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
            const Point3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
            const Point3 ad{d.x - a.x, d.y - a.y, d.z - a.z};
            const Point3 n_ac_ad{ac.y * ad.z - ac.z * ad.y,
                                 ac.z * ad.x - ac.x * ad.z,
                                 ac.x * ad.y - ac.y * ad.x};
            const double det = ab.x * n_ac_ad.x + ab.y * n_ac_ad.y +
                               ab.z * n_ac_ad.z;
            if (std::abs(det) < 1e-10) continue;

            const Point3 nb{n_ac_ad.x / det, n_ac_ad.y / det, n_ac_ad.z / det};
            const Point3 n_ad_ab{ad.y * ab.z - ad.z * ab.y,
                                 ad.z * ab.x - ad.x * ab.z,
                                 ad.x * ab.y - ad.y * ab.x};
            const Point3 nc{n_ad_ab.x / det, n_ad_ab.y / det, n_ad_ab.z / det};
            const Point3 n_ab_ac{ab.y * ac.z - ab.z * ac.y,
                                 ab.z * ac.x - ab.x * ac.z,
                                 ab.x * ac.y - ab.y * ac.x};
            const Point3 nd{n_ab_ac.x / det, n_ab_ac.y / det, n_ab_ac.z / det};

            for (size_t x = x0; x < x1; ++x) {
                const double dx = static_cast<double>(x) - a.x;
                for (size_t y = y0; y < y1; ++y) {
                    const double dy = static_cast<double>(y) - a.y;
                    const double b_xy = dx * nb.x + dy * nb.y;
                    const double c_xy = dx * nc.x + dy * nc.y;
                    const double d_xy = dx * nd.x + dy * nd.y;
                    for (size_t z = z0; z < z1; ++z) {
                        const double dz = static_cast<double>(z) - a.z;
                        const double wb = b_xy + dz * nb.z;
                        const double wc = c_xy + dz * nc.z;
                        const double wd = d_xy + dz * nd.z;
                        if (std::min({wb, wc, wd}) >= -kEpsilon &&
                            wb + wc + wd <= 1.0 + kEpsilon) {
                            occupancy[z * layer + y * nx + x] = 1;
                        }
                    }
                }
            }
        }
    }
    report(progress, "rasterize", 0.40, 0.75, 1.0);
}

size_t keep_largest_component(std::vector<uint8_t>& occupancy,
                              size_t nx, size_t ny, size_t nz,
                              const grdecl_core::ProgressCallback& progress = {}) {
    const size_t layer = nx * ny;
    std::vector<int32_t> labels(occupancy.size(), 0);
    std::vector<uint64_t> sizes(1, 0);
    std::vector<size_t> queue;

    for (size_t seed = 0; seed < occupancy.size(); ++seed) {
        if (progress && (seed % 65536 == 0)) {
            report(progress, "components", 0.75, 0.85,
                   static_cast<double>(seed) / occupancy.size());
        }
        if (occupancy[seed] == 0 || labels[seed] != 0) continue;
        const int32_t label = static_cast<int32_t>(sizes.size());
        sizes.push_back(0);
        queue.clear();
        queue.push_back(seed);
        labels[seed] = label;

        for (size_t head = 0; head < queue.size(); ++head) {
            const size_t current = queue[head];
            ++sizes[static_cast<size_t>(label)];
            const size_t x = current % nx;
            const size_t y = (current / nx) % ny;
            const size_t z = current / layer;

            auto visit = [&](size_t neighbor) {
                if (occupancy[neighbor] != 0 && labels[neighbor] == 0) {
                    labels[neighbor] = label;
                    queue.push_back(neighbor);
                }
            };
            if (x > 0) visit(current - 1);
            if (x + 1 < nx) visit(current + 1);
            if (y > 0) visit(current - nx);
            if (y + 1 < ny) visit(current + nx);
            if (z > 0) visit(current - layer);
            if (z + 1 < nz) visit(current + layer);
        }
    }

    report(progress, "components", 0.75, 0.85, 1.0);
    if (sizes.size() <= 1) return 0;
    size_t largest = 1;
    for (size_t i = 2; i < sizes.size(); ++i) {
        if (sizes[i] > sizes[largest]) largest = i;
    }

    for (size_t i = 0; i < occupancy.size(); ++i) {
        if (labels[i] != static_cast<int32_t>(largest)) occupancy[i] = 0;
    }
    return sizes[largest];
}

size_t count_components(const std::vector<uint8_t>& occupancy) {
    size_t count = 0;
    for (uint8_t value : occupancy) count += value != 0 ? 1u : 0u;
    return count;
}

} // namespace

std::string find_property_file(const std::string& deck_path,
                               const std::string& keyword) {
    const fs::path parent = fs::path(deck_path).parent_path();
    std::vector<fs::path> dirs;
    for (const char* folder : {"paramaters", "parameters"}) {
        const fs::path dir = parent / folder;
        if (fs::is_directory(dir)) dirs.push_back(dir);
    }
    // Petrel экспортирует папку и как Paramaters, и как parameters.
    if (fs::is_directory(parent)) {
        for (const auto& entry : fs::directory_iterator(parent)) {
            if (!entry.is_directory()) continue;
            const std::string name = lower_copy(entry.path().filename().string());
            if (name != "paramaters" && name != "parameters") continue;
            if (std::find(dirs.begin(), dirs.end(), entry.path()) == dirs.end()) {
                dirs.push_back(entry.path());
            }
        }
    }

    for (const fs::path& dir : dirs) {
        for (const char* name : {"sat_zones.GRDECL", "sat_zones.grdecl"}) {
            const fs::path preferred = dir / name;
            if (fs::exists(preferred) && !find_keyword(preferred, keyword).empty()) {
                return preferred.string();
            }
        }

        for (const auto& entry : fs::directory_iterator(dir)) {
            if (!entry.is_regular_file()) continue;
            if (lower_copy(entry.path().extension().string()) != ".grdecl") continue;
            if (!find_keyword(entry.path(), keyword).empty()) {
                return entry.path().string();
            }
        }
    }
    return {};
}

std::vector<std::string> find_property_keywords(const std::string& property_path) {
    Parser parser(property_path);
    if (!parser.load()) return {};
    std::vector<std::string> found;
    for (const char* keyword : kPropertyKeywords) {
        if (parser.has_keyword(keyword)) found.emplace_back(keyword);
    }
    return found;
}

std::vector<PropertyCode> list_property_codes(
    const std::string& deck_path,
    const std::string& property_path,
    const std::string& keyword,
    const grdecl_core::ProgressCallback& progress_raw) {
    const auto progress = make_monotonic(progress_raw);
    report(progress, "load", 0.0, 0.5, 0.0);
    Parser deck(deck_path);
    deck.set_progress([&](const char*, double fraction) {
        report(progress, "load", 0.0, 0.5, fraction);
        return true;
    });
    if (!deck.load()) return {};
    const auto dims = deck.get_specgrid();
    if (dims.size() != 3) return {};
    const size_t total_cells = static_cast<size_t>(dims[0]) *
                               static_cast<size_t>(dims[1]) *
                               static_cast<size_t>(dims[2]);
    deck.set_progress([&](const char*, double fraction) {
        report(progress, "parse ACTNUM", 0.5, 0.6, fraction);
        return true;
    }, total_cells);
    auto actnum = deck.parse_keyword("ACTNUM");

    Parser property(property_path);
    property.set_progress([&](const char*, double fraction) {
        report(progress, "load property", 0.6, 0.7, fraction);
        return true;
    });
    if (!property.load()) return {};
    property.set_progress([&](const char*, double fraction) {
        report(progress, "parse property", 0.7, 1.0, fraction);
        return true;
    }, total_cells);
    auto categories = property.parse_keyword(keyword);
    if (categories.empty()) return {};

    const size_t total = static_cast<size_t>(dims[0]) *
                         static_cast<size_t>(dims[1]) *
                         static_cast<size_t>(dims[2]);
    std::map<int, PropertyCode> by_code;
    for (size_t i = 0; i < std::min(total, categories.size()); ++i) {
        const int code = static_cast<int>(categories[i]);
        PropertyCode& item = by_code[code];
        item.code = code;
        ++item.total_cells;
        if (i < actnum.size() && actnum[i] >= 0.5f) ++item.active_cells;
    }

    std::vector<PropertyCode> result;
    result.reserve(by_code.size());
    for (const auto& entry : by_code) result.push_back(entry.second);
    return result;
}

PrintResult build_print_mesh(const std::string& deck_path,
                             const std::string& property_path,
                             const std::string& keyword,
                             const PrintOptions& options) {
    PrintResult result;

    const double layer_pitch = options.layer_pitch_mm > 0.0
                                   ? options.layer_pitch_mm
                                   : options.pitch_mm;
    if (options.size_mm <= 0.0 || options.pitch_mm <= 0.0 ||
        layer_pitch <= 0.0 || options.vertical_scale <= 0.0) {
        result.error = "size, pitch and vertical scale must be positive";
        return result;
    }

    const auto progress = make_monotonic(options.progress);
    report(progress, "load", 0.0, 0.05, 0.0);
    Parser deck(deck_path);
    deck.set_progress([&](const char*, double fraction) {
        report(progress, "load", 0.0, 0.05, fraction);
        return true;
    });
    if (!deck.load()) {
        result.error = "cannot load " + deck_path;
        return result;
    }
    report(progress, "load", 0.0, 0.05, 1.0);
    const auto dims = deck.get_specgrid();
    if (dims.size() != 3) {
        result.error = "SPECGRID is missing in " + deck_path;
        return result;
    }

    const size_t total_cells = static_cast<size_t>(dims[0]) *
                               static_cast<size_t>(dims[1]) *
                               static_cast<size_t>(dims[2]);
    // Раньше каждый keyword читал deck заново — три полных прохода.
    // Теперь COORD/ZCORN/ACTNUM разбираются за один проход по файлам.
    std::vector<Parser::KeywordRequest> deck_requests(3);
    deck_requests[0].keyword = "COORD";
    deck_requests[0].expected_values =
        6ull * (static_cast<size_t>(dims[0]) + 1) *
              (static_cast<size_t>(dims[1]) + 1);
    deck_requests[1].keyword = "ZCORN";
    deck_requests[1].expected_values = 8ull * total_cells;
    deck_requests[2].keyword = "ACTNUM";
    deck_requests[2].expected_values = total_cells;

    auto deck_progress = [&](const char* stage, double fraction) {
        const std::string name(stage);
        double lo = 0.05, hi = 0.25;
        if (name == "parse COORD") { lo = 0.05; hi = 0.07; }
        else if (name == "parse ZCORN") { lo = 0.07; hi = 0.20; }
        else if (name == "parse ACTNUM") { lo = 0.20; hi = 0.25; }
        report(progress, stage, lo, hi, fraction);
        return true;
    };
    if (!deck.parse_keywords(deck_requests, deck_progress)) {
        result.error = "COORD/ZCORN/ACTNUM are missing in " + deck_path;
        return result;
    }
    auto coords = std::move(deck_requests[0].values);
    auto zcorn = std::move(deck_requests[1].values);
    auto actnum = std::move(deck_requests[2].values);

    std::string size_error;
    if (!grdecl_core::validate_deck_sizes(
            dims, {coords.size(), zcorn.size(), actnum.size()}, size_error)) {
        result.error = size_error + " in " + deck_path;
        return result;
    }
    if (actnum.empty()) {
        result.error = "ACTNUM is missing in " + deck_path;
        return result;
    }

    std::vector<float> categories;
    if (!options.all_cells) {
        report(progress, "load property", 0.25, 0.26, 0.0);
        Parser property(property_path);
        property.set_progress([&](const char*, double fraction) {
            report(progress, "load property", 0.25, 0.26, fraction);
            return true;
        });
        if (!property.load()) {
            result.error = "cannot load " + property_path;
            return result;
        }
        report(progress, "load property", 0.25, 0.26, 1.0);

        auto parse_property_keywords = [&](const std::vector<std::string>& names) {
            std::vector<Parser::KeywordRequest> requests;
            requests.reserve(names.size());
            for (const auto& name : names) {
                Parser::KeywordRequest request;
                request.keyword = name;
                request.expected_values = total_cells;
                requests.push_back(std::move(request));
            }
            auto callback = [&](const char* stage, double fraction) {
                report(progress, "parse property", 0.26, 0.30, fraction);
                return true;
            };
            property.parse_keywords(requests, callback);
            return requests;
        };
        std::string used_keyword = keyword;
        auto property_requests = parse_property_keywords({used_keyword});
        categories = std::move(property_requests[0].values);
        if (categories.empty()) {
            // Mel экспортирует свойство как SAT_ZONES, jurasic/ach — как FLUIDS.
            // Один проход на все кандидаты: раньше каждый пробовался отдельно.
            std::vector<std::string> alternatives;
            for (const char* candidate : kPropertyKeywords) {
                if (lower_copy(candidate) == lower_copy(used_keyword)) continue;
                if (!property.has_keyword(candidate)) continue;
                alternatives.emplace_back(candidate);
            }
            if (!alternatives.empty()) {
                auto candidates = parse_property_keywords(alternatives);
                for (size_t i = 0; i < candidates.size(); ++i) {
                    if (candidates[i].values.empty()) continue;
                    used_keyword = alternatives[i];
                    categories = std::move(candidates[i].values);
                    break;
                }
            }
        }
        if (categories.empty()) {
            result.error = keyword + " is missing in " + property_path;
            return result;
        }
        if (!grdecl_core::validate_property_size(
                dims, categories.size(), used_keyword, property_path, size_error)) {
            result.error = size_error;
            return result;
        }
        result.property_keyword = used_keyword;
    }
    result.all_cells = options.all_cells;

    std::vector<Cell> cells;
    if (!build_cells(dims, coords, zcorn, actnum, categories, options.all_cells,
                     options.code, cells, progress)) {
        result.error = "COORD/ZCORN/ACTNUM/property have inconsistent sizes";
        return result;
    }
    result.selected_cells = cells.size();
    // На больших decks ZCORN/ACTNUM/property занимают гигабайты. После
    // выбора ячеек они больше не нужны — освобождаем до растеризации.
    std::vector<float>().swap(coords);
    std::vector<float>().swap(zcorn);
    std::vector<float>().swap(actnum);
    std::vector<float>().swap(categories);
    if (cells.empty()) {
        result.error = options.all_cells
            ? "no active cells (ACTNUM)"
            : "no active cells with code " + std::to_string(options.code);
        return result;
    }

    Point3 low{std::numeric_limits<double>::max(),
               std::numeric_limits<double>::max(),
               std::numeric_limits<double>::max()};
    Point3 high{-low.x, -low.y, -low.z};
    for (const Cell& cell : cells) {
        for (const Point3& p : cell.p) {
            low.x = std::min(low.x, p.x);
            low.y = std::min(low.y, p.y);
            low.z = std::min(low.z, p.z);
            high.x = std::max(high.x, p.x);
            high.y = std::max(high.y, p.y);
            high.z = std::max(high.z, p.z);
        }
    }
    const double span_x = high.x - low.x;
    const double span_y = high.y - low.y;
    const double span_z = high.z - low.z;
    if (span_x <= 0.0 || span_y <= 0.0 || span_z <= 0.0) {
        result.error = "selected cells do not span a 3D volume";
        return result;
    }

    const double scale = options.size_mm / std::max(span_x, span_y);
    const double sx = scale / options.pitch_mm;
    const double sy = sx;
    const double sz = scale * options.vertical_scale / layer_pitch;
    const double border = 1.5; // Пустой запас, чтобы контур был замкнутым.

    double max_x = 0.0, max_y = 0.0, max_z = 0.0;
    for (Cell& cell : cells) {
        for (Point3& p : cell.p) {
            p.x = (p.x - low.x) * sx + border;
            p.y = (p.y - low.y) * sy + border;
            p.z = (p.z - low.z) * sz + border;
            max_x = std::max(max_x, p.x);
            max_y = std::max(max_y, p.y);
            max_z = std::max(max_z, p.z);
        }
    }

    const size_t gx = static_cast<size_t>(std::ceil(max_x)) + 2;
    const size_t gy = static_cast<size_t>(std::ceil(max_y)) + 2;
    const size_t gz = static_cast<size_t>(std::ceil(max_z)) + 2;
    if (gx < 3 || gy < 3 || gz < 3 ||
        gx > kMaxVoxels / gy || gx * gy > kMaxVoxels / gz) {
        result.error = "sampling grid is too large; increase pitch";
        return result;
    }
    result.grid_x = gx;
    result.grid_y = gy;
    result.grid_z = gz;

    std::vector<uint8_t> occupancy(gx * gy * gz, 0);
    rasterize(cells, occupancy, gx, gy, gz, progress);
    std::vector<Cell>().swap(cells);

    result.sampled_voxels = count_components(occupancy);
    if (result.sampled_voxels == 0) {
        // Без чисел эта ошибка бесполезна: пользователь не понимает, менять
        // pitch, size или просто выбрать другой код. Сообщаем всё, что есть.
        result.error = "no cell interiors were sampled: " +
            std::to_string(result.selected_cells) + " cells, grid " +
            std::to_string(gx) + "x" + std::to_string(gy) + "x" +
            std::to_string(gz) + ", pitch=" +
            std::to_string(options.pitch_mm) + " mm, layer=" +
            std::to_string(layer_pitch) + " mm, size=" +
            std::to_string(options.size_mm) +
            " mm; decrease pitch/layer or increase size";
        return result;
    }

    // Число связных тел считаем до фильтрации, чтобы отчёт не зависел от флага.
    {
        std::vector<uint8_t> probe = occupancy;
        std::vector<int32_t> labels(probe.size(), 0);
        size_t bodies = 0;
        std::vector<size_t> queue;
        const size_t layer = gx * gy;
        for (size_t seed = 0; seed < probe.size(); ++seed) {
            if (progress && (seed % 65536 == 0)) {
                report(progress, "components", 0.85, 0.90,
                       static_cast<double>(seed) / probe.size());
            }
            if (probe[seed] == 0 || labels[seed] != 0) continue;
            ++bodies;
            const int32_t label = static_cast<int32_t>(bodies);
            queue.clear();
            queue.push_back(seed);
            labels[seed] = label;
            for (size_t head = 0; head < queue.size(); ++head) {
                const size_t current = queue[head];
                const size_t x = current % gx;
                const size_t y = (current / gx) % gy;
                const size_t z = current / layer;
                auto visit = [&](size_t n) {
                    if (probe[n] != 0 && labels[n] == 0) {
                        labels[n] = label;
                        queue.push_back(n);
                    }
                };
                if (x > 0) visit(current - 1);
                if (x + 1 < gx) visit(current + 1);
                if (y > 0) visit(current - gx);
                if (y + 1 < gy) visit(current + gx);
                if (z > 0) visit(current - layer);
                if (z + 1 < gz) visit(current + layer);
            }
        }
        result.bodies = bodies;
    }

    if (options.largest_body_only) {
        result.sampled_voxels = keep_largest_component(occupancy, gx, gy, gz);
    }

    TriangleMesh mesh = polygonize(
        occupancy, gx, gy, gz,
        options.pitch_mm, options.pitch_mm, layer_pitch, 0.55,
        [&](double fraction) {
            report(progress, "polygonize", 0.90, 1.0, fraction);
            return true;
        });
    occupancy.clear();

    MeshValidation validation = validate_mesh(mesh);
    if (!validation.watertight) {
        result.error = "surface is not watertight: " + validation.error;
        return result;
    }
    if (validation.volume < 0.0) {
        flip_winding(mesh);
    }

    result.triangles = mesh.vertices.size() / 9;
    if (result.triangles == 0) {
        result.error = "polygonization produced no triangles";
        return result;
    }
    result.vertices = std::move(mesh.vertices);
    result.ok = true;
    return result;
}

} // namespace grdecl_print
