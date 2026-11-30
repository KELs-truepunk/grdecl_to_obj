#include "print/marching_tetrahedra.hpp"

#include "core/progress.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <thread>
#include <tuple>
#include <vector>

namespace grdecl_print {

namespace {

constexpr double kQuantum = 1e-6; // 1 нанометр — для сравнения вершин рёбер.

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;

    Vec3 operator+(const Vec3& other) const { return {x + other.x, y + other.y, z + other.z}; }
    Vec3 operator-(const Vec3& other) const { return {x - other.x, y - other.y, z - other.z}; }
    Vec3 operator*(double scale) const { return {x * scale, y * scale, z * scale}; }
};

Vec3 operator*(double scale, const Vec3& v) { return v * scale; }

double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

using VertexKey = std::tuple<int64_t, int64_t, int64_t>;

struct VertexKeyHash {
    size_t operator()(const VertexKey& key) const {
        uint64_t value = static_cast<uint64_t>(std::get<0>(key)) *
                         0x9E3779B97F4A7C15ull;
        value ^= static_cast<uint64_t>(std::get<1>(key)) *
                 0xC2B2AE3D27D4EB4Full;
        value ^= static_cast<uint64_t>(std::get<2>(key)) *
                 0x165667B19E3779F9ull;
        value ^= value >> 29;
        value *= 0xBF58476D1CE4E5B9ull;
        value ^= value >> 32;
        return static_cast<size_t>(value);
    }
};

struct EdgeKey {
    VertexKey first;
    VertexKey second;
    bool operator==(const EdgeKey& other) const {
        return first == other.first && second == other.second;
    }
};

struct EdgeUse {
    uint32_t first_triangle = 0;
    int first_direction = 0;
    int uses = 0;
    bool consistent = true;
};

// Плоская таблица с открытой адресацией: на 300k+ рёбер она избегает
// выделения одного узла на ребро, как std::map/std::unordered_map, и
// работает в 3-4 раза быстрее при проверке watertight.
class EdgeTable {
public:
    explicit EdgeTable(size_t expected_edges) {
        size_t capacity = 1;
        while (capacity < expected_edges * 2) capacity <<= 1;
        slots_.resize(capacity);
        mask_ = capacity - 1;
    }

    EdgeUse& get(const EdgeKey& key) {
        // Два 64-битных отпечатка вместо двух tuple<int64,int64,int64>:
        // таблица вдвое меньше, а вероятность коллизии пренебрежимо мала.
        const uint64_t first = VertexKeyHash{}(key.first);
        const uint64_t second = VertexKeyHash{}(key.second);
        uint64_t mixed = first ^ (second + 0x9E3779B97F4A7C15ull +
                                  (first << 6) + (first >> 2));
        mixed ^= mixed >> 33;
        size_t index = static_cast<size_t>(mixed) & mask_;
        while (slots_[index].use.uses != 0 &&
               !(slots_[index].first == first &&
                 slots_[index].second == second)) {
            index = (index + 1) & mask_;
        }
        if (slots_[index].use.uses == 0) {
            slots_[index].first = first;
            slots_[index].second = second;
        }
        return slots_[index].use;
    }

    template <class Callback>
    void for_each_used(Callback&& callback) const {
        for (const Slot& slot : slots_) {
            if (slot.use.uses != 0) callback(slot.use);
        }
    }

private:
    struct Slot {
        uint64_t first = 0;
        uint64_t second = 0;
        EdgeUse use;
    };
    std::vector<Slot> slots_;
    size_t mask_ = 0;
};

VertexKey make_key(const Vec3& p) {
    return {static_cast<int64_t>(std::llround(p.x / kQuantum)),
            static_cast<int64_t>(std::llround(p.y / kQuantum)),
            static_cast<int64_t>(std::llround(p.z / kQuantum))};
}

// Одинаковое разбиение на тетраэдры для всех кубов: соседние кубы используют
// одну и ту же диагональ на общей грани, поэтому поверхность получается закрытой.
constexpr int kTetrahedra[6][4] = {
    {0, 1, 3, 7}, {0, 1, 5, 7}, {0, 2, 3, 7},
    {0, 2, 6, 7}, {0, 4, 5, 7}, {0, 4, 6, 7}
};

void emit_triangle(std::vector<double>& out,
                   const Vec3& p0, const Vec3& p1, const Vec3& p2,
                   const Vec3& gradient, double sx, double sy, double sz) {
    const Vec3 n = cross(p1 - p0, p2 - p0);
    if (dot(n, n) < 1e-24) return; // Вырожденный треугольник.

    // Нормаль должна быть направлена изнутри наружу, то есть против градиента.
    const bool reverse = dot(n, gradient) > 0.0;
    const Vec3& a = p0;
    const Vec3& b = reverse ? p2 : p1;
    const Vec3& c = reverse ? p1 : p2;

    const Vec3 scaled[3] = {
        {a.x * sx, a.y * sy, a.z * sz},
        {b.x * sx, b.y * sy, b.z * sz},
        {c.x * sx, c.y * sy, c.z * sz}
    };
    for (const Vec3& p : scaled) {
        out.push_back(p.x);
        out.push_back(p.y);
        out.push_back(p.z);
    }
}

} // namespace

TriangleMesh polygonize(const std::vector<uint8_t>& occupancy,
                         size_t nx, size_t ny, size_t nz,
                         double sx, double sy, double sz,
                         double level, const VoxelProgress& progress) {
    TriangleMesh mesh;
    if (nx < 2 || ny < 2 || nz < 2) return mesh;
    if (occupancy.size() < nx * ny * nz) return mesh;

    const size_t layer = nx * ny;
    mesh.vertices.reserve(1024 * 9);

    // Обработка одного z-слоя. Слои независимы: соседние слои читают одну и
    // ту же маску, но пишут в свой буфер, поэтому результат детерминирован
    // при любом числе потоков — главное склеить буферы по порядку z.
    auto process_slice = [&](size_t z, std::vector<double>& out) {
        for (size_t y = 0; y + 1 < ny; ++y) {
            for (size_t x = 0; x + 1 < nx; ++x) {
                Vec3 lattice[8];
                double value[8];
                bool any_in = false;
                bool any_out = false;

                for (int corner = 0; corner < 8; ++corner) {
                    const size_t dx = static_cast<size_t>(corner & 1);
                    const size_t dy = static_cast<size_t>((corner >> 1) & 1);
                    const size_t dz = static_cast<size_t>((corner >> 2) & 1);
                    lattice[corner] = {static_cast<double>(x + dx),
                                       static_cast<double>(y + dy),
                                       static_cast<double>(z + dz)};
                    value[corner] = static_cast<double>(
                        occupancy[(z + dz) * layer + (y + dy) * nx + (x + dx)]);
                    if (value[corner] > level) any_in = true;
                    else any_out = true;
                }
                if (!any_in || !any_out) continue;

                for (const auto& tet : kTetrahedra) {
                    const int i0 = tet[0], i1 = tet[1], i2 = tet[2], i3 = tet[3];
                    const Vec3 ab = lattice[i1] - lattice[i0];
                    const Vec3 ac = lattice[i2] - lattice[i0];
                    const Vec3 ad = lattice[i3] - lattice[i0];
                    const double det = dot(ab, cross(ac, ad));
                    if (std::abs(det) < 1e-12) continue;

                    const Vec3 nb = cross(ac, ad) * (1.0 / det);
                    const Vec3 nc = cross(ad, ab) * (1.0 / det);
                    const Vec3 nd = cross(ab, ac) * (1.0 / det);
                    const Vec3 gradient =
                        (value[i1] - value[i0]) * nb +
                        (value[i2] - value[i0]) * nc +
                        (value[i3] - value[i0]) * nd;
                    if (dot(gradient, gradient) < 1e-24) continue;

                    std::array<int, 4> inside;
                    size_t inside_count = 0;
                    std::array<int, 4> outside;
                    size_t outside_count = 0;
                    for (int index : tet) {
                        if (value[index] > level) inside[inside_count++] = index;
                        else outside[outside_count++] = index;
                    }

                    auto crossing = [&](int from, int to) {
                        const double t = (level - value[from]) / (value[to] - value[from]);
                        return lattice[from] + (lattice[to] - lattice[from]) * t;
                    };

                    if (inside_count == 1) {
                        const int a = inside[0];
                        emit_triangle(out,
                                      crossing(a, outside[0]),
                                      crossing(a, outside[1]),
                                      crossing(a, outside[2]),
                                      gradient, sx, sy, sz);
                    } else if (inside_count == 3) {
                        const int a = outside[0];
                        emit_triangle(out,
                                      crossing(a, inside[0]),
                                      crossing(a, inside[1]),
                                      crossing(a, inside[2]),
                                      gradient, sx, sy, sz);
                    } else if (inside_count == 2) {
                        const int a = inside[0];
                        const int b = inside[1];
                        const int c = outside[0];
                        const int d = outside[1];
                        const Vec3 ac_pt = crossing(a, c);
                        const Vec3 ad_pt = crossing(a, d);
                        const Vec3 bc_pt = crossing(b, c);
                        const Vec3 bd_pt = crossing(b, d);
                        emit_triangle(out, ac_pt, ad_pt, bd_pt, gradient, sx, sy, sz);
                        emit_triangle(out, ac_pt, bd_pt, bc_pt, gradient, sx, sy, sz);
                    }
                }
            }
        }
    };

    std::atomic<bool> cancelled{false};
    auto report = [&](size_t z) {
        if (progress && !progress(static_cast<double>(z) / nz)) {
            cancelled.store(true);
        }
    };

    // Последний слой z = nz-1 не обрабатывается: куб требует z и z+1.
    const size_t slice_count = nz - 1;
    unsigned workers = std::thread::hardware_concurrency();
    const bool parallel = workers > 1 && slice_count >= 4 &&
                          nx * ny * nz >= 100000 &&
                          std::getenv("GRDECL_NO_THREADS") == nullptr;
    if (parallel) {
        workers = std::min<unsigned>(workers, 8);
        workers = std::min<unsigned>(workers, static_cast<unsigned>(slice_count));
        const size_t chunk = (slice_count + workers - 1) / workers;
        std::vector<std::vector<double>> buffers(workers);
        std::vector<std::thread> threads;
        threads.reserve(workers);
        for (unsigned w = 0; w < workers; ++w) {
            const size_t begin = static_cast<size_t>(w) * chunk;
            const size_t end = std::min(slice_count, begin + chunk);
            threads.emplace_back([&, begin, end, w] {
                for (size_t z = begin; z < end && !cancelled.load(); ++z) {
                    report(z);
                    if (cancelled.load()) break;
                    process_slice(z, buffers[w]);
                }
            });
        }
        for (auto& thread : threads) thread.join();
        if (cancelled.load()) throw grdecl_core::Cancelled();
        for (auto& buffer : buffers) {
            mesh.vertices.insert(mesh.vertices.end(),
                                 buffer.begin(), buffer.end());
        }
    } else {
        for (size_t z = 0; z + 1 < nz; ++z) {
            report(z);
            if (cancelled.load()) throw grdecl_core::Cancelled();
            process_slice(z, mesh.vertices);
        }
    }

    if (progress && !progress(1.0)) throw grdecl_core::Cancelled();
    return mesh;
}

double signed_volume(const TriangleMesh& mesh) {
    double volume = 0.0;
    for (size_t i = 0; i + 8 < mesh.vertices.size(); i += 9) {
        const Vec3 a{mesh.vertices[i], mesh.vertices[i + 1], mesh.vertices[i + 2]};
        const Vec3 b{mesh.vertices[i + 3], mesh.vertices[i + 4], mesh.vertices[i + 5]};
        const Vec3 c{mesh.vertices[i + 6], mesh.vertices[i + 7], mesh.vertices[i + 8]};
        volume += dot(a, cross(b, c)) / 6.0;
    }
    return volume;
}

void flip_winding(TriangleMesh& mesh) {
    for (size_t i = 0; i + 8 < mesh.vertices.size(); i += 9) {
        for (int axis = 0; axis < 3; ++axis) {
            std::swap(mesh.vertices[i + 3 + axis], mesh.vertices[i + 6 + axis]);
        }
    }
}

MeshValidation validate_mesh(const TriangleMesh& mesh) {
    MeshValidation result;
    result.volume = signed_volume(mesh);
    if (mesh.vertices.size() % 9 != 0 || mesh.vertices.empty()) {
        result.error = "empty or malformed triangle mesh";
        return result;
    }

    const size_t triangles = mesh.vertices.size() / 9;
    EdgeTable edges(triangles * 3);
    for (size_t t = 0; t < triangles; ++t) {
        const size_t offset = t * 9;
        VertexKey v[3];
        for (int corner = 0; corner < 3; ++corner) {
            v[corner] = make_key({mesh.vertices[offset + corner * 3],
                                  mesh.vertices[offset + corner * 3 + 1],
                                  mesh.vertices[offset + corner * 3 + 2]});
        }
        for (int edge = 0; edge < 3; ++edge) {
            const VertexKey a = v[edge];
            const VertexKey b = v[(edge + 1) % 3];
            const EdgeKey key = a < b ? EdgeKey{a, b} : EdgeKey{b, a};
            const int direction = a < b ? 1 : -1;
            EdgeUse& use = edges.get(key);
            if (use.uses == 0) {
                use.first_triangle = static_cast<uint32_t>(t);
                use.first_direction = direction;
            } else if (use.first_direction == direction) {
                use.consistent = false;
            }
            ++use.uses;
        }
    }

    size_t boundary_edges = 0;
    size_t bad_edges = 0;
    edges.for_each_used([&](const EdgeUse& use) {
        if (use.uses != 2) ++boundary_edges;
        else if (!use.consistent) ++bad_edges;
    });

    result.watertight = boundary_edges == 0;
    result.consistent_winding = bad_edges == 0 && result.watertight;
    if (!result.watertight) {
        result.error = std::to_string(boundary_edges) + " non-manifold edges";
    } else if (!result.consistent_winding) {
        result.error = std::to_string(bad_edges) + " inconsistently wound edges";
    }
    return result;
}

} // namespace grdecl_print
