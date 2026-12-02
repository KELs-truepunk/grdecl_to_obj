#include "editor/mesh_editor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <numeric>
#include <queue>
#include <set>
#include <tuple>
#include <vector>

namespace grdecl_editor {

namespace {

constexpr size_t kUndoDepth = 10;
constexpr double kPlaneEpsilon = 1e-7;

struct Point3 {
    double x = 0.0, y = 0.0, z = 0.0;
};

Point3 operator+(const Point3& a, const Point3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Point3 operator-(const Point3& a, const Point3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point3 operator*(const Point3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }

double dot(const Point3& a, const Point3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Point3 cross(const Point3& a, const Point3& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

using VertexKey = std::tuple<int64_t, int64_t, int64_t>;
VertexKey key_of(const Point3& p, double quantum = 1e-6) {
    return {static_cast<int64_t>(std::llround(p.x / quantum)),
            static_cast<int64_t>(std::llround(p.y / quantum)),
            static_cast<int64_t>(std::llround(p.z / quantum))};
}

template <typename Fn>
void for_each_grid_point(GridState& state, Fn&& fn) {
    for (size_t i = 0; i + 2 < state.vertices.size(); i += 3) {
        fn(state.vertices[i], state.vertices[i + 1], state.vertices[i + 2]);
    }
}

template <typename Fn>
void for_each_print_point(PrintState& state, Fn&& fn) {
    for (size_t i = 0; i + 2 < state.triangles.size(); i += 3) {
        fn(state.triangles[i], state.triangles[i + 1], state.triangles[i + 2]);
    }
}

struct Bounds {
    Point3 low{1e30, 1e30, 1e30};
    Point3 high{-1e30, -1e30, -1e30};

    void add(const Point3& p) {
        low.x = std::min(low.x, p.x);
        low.y = std::min(low.y, p.y);
        low.z = std::min(low.z, p.z);
        high.x = std::max(high.x, p.x);
        high.y = std::max(high.y, p.y);
        high.z = std::max(high.z, p.z);
    }
    Point3 center() const { return (low + high) * 0.5; }
    bool valid() const { return low.x <= high.x; }
};

Bounds grid_bounds(const GridState& state) {
    Bounds bounds;
    for (size_t i = 0; i + 2 < state.vertices.size(); i += 3) {
        bounds.add({state.vertices[i], state.vertices[i + 1], state.vertices[i + 2]});
    }
    return bounds;
}

Bounds print_bounds(const PrintState& state) {
    Bounds bounds;
    for (size_t i = 0; i + 2 < state.triangles.size(); i += 3) {
        bounds.add({state.triangles[i], state.triangles[i + 1], state.triangles[i + 2]});
    }
    return bounds;
}

Point3 rotate_vector(Point3 p, int axis, double angle) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    if (axis == 0) return {p.x, c * p.y - s * p.z, s * p.y + c * p.z};
    if (axis == 1) return {c * p.x + s * p.z, p.y, -s * p.x + c * p.z};
    return {c * p.x - s * p.y, s * p.x + c * p.y, p.z};
}

double signed_distance(const Plane& plane, const Point3& p) {
    return plane.nx * p.x + plane.ny * p.y + plane.nz * p.z - plane.d;
}

Point3 intersection(const Point3& a, const Point3& b,
                    const Plane& plane) {
    const double da = signed_distance(plane, a);
    const double db = signed_distance(plane, b);
    const double t = da / (da - db);
    return a + (b - a) * t;
}

bool clip_print(PrintState& state, const Plane& plane) {
    std::vector<double> output;
    std::vector<Point3> boundary_points;
    std::map<VertexKey, size_t> boundary_ids;
    std::vector<std::pair<size_t, size_t>> boundary_edges;

    auto register_point = [&](const Point3& p) {
        const VertexKey key = key_of(p);
        auto found = boundary_ids.find(key);
        if (found != boundary_ids.end()) return found->second;
        const size_t id = boundary_points.size();
        boundary_points.push_back(p);
        boundary_ids.emplace(key, id);
        return id;
    };

    output.reserve(state.triangles.size());
    for (size_t i = 0; i + 8 < state.triangles.size(); i += 9) {
        const Point3 v[3] = {
            {state.triangles[i + 0], state.triangles[i + 1], state.triangles[i + 2]},
            {state.triangles[i + 3], state.triangles[i + 4], state.triangles[i + 5]},
            {state.triangles[i + 6], state.triangles[i + 7], state.triangles[i + 8]}
        };
        const double dist[3] = {
            signed_distance(plane, v[0]),
            signed_distance(plane, v[1]),
            signed_distance(plane, v[2])
        };
        int mask = 0;
        for (int corner = 0; corner < 3; ++corner) {
            if (dist[corner] <= 0.0) mask |= 1 << corner;
        }
        if (mask == 0) continue;
        if (mask == 7) {
            for (const Point3& p : v) {
                output.push_back(p.x);
                output.push_back(p.y);
                output.push_back(p.z);
            }
            continue;
        }

        // Отсекаем многоугольник по рёбрам исходного треугольника.
        std::vector<Point3> polygon;
        for (int edge = 0; edge < 3; ++edge) {
            const int next = (edge + 1) % 3;
            const bool in_a = dist[edge] <= 0.0;
            const bool in_b = dist[next] <= 0.0;
            if (in_a) polygon.push_back(v[edge]);
            if (in_a != in_b) polygon.push_back(intersection(v[edge], v[next], plane));
        }
        // Убираем повторные точки, возникающие когда вершина лежит в плоскости.
        std::vector<Point3> clean;
        for (const Point3& p : polygon) {
            if (clean.empty() || std::abs((p - clean.back()).x) > 1e-9 ||
                std::abs((p - clean.back()).y) > 1e-9 ||
                std::abs((p - clean.back()).z) > 1e-9) {
                clean.push_back(p);
            }
        }
        if (clean.size() > 2) {
            const double gap = std::abs((clean.front() - clean.back()).x) +
                               std::abs((clean.front() - clean.back()).y) +
                               std::abs((clean.front() - clean.back()).z);
            if (gap < 1e-9) clean.pop_back();
        }
        polygon = std::move(clean);

        // Ребро среза нужно зарегистрировать даже для вырожденного многоугольника
        // (две вершины в плоскости и одна снаружи): оно всё равно является частью
        // границы крышки.
        for (size_t e = 0; e + 1 < polygon.size(); ++e) {
            const Point3& a = polygon[e];
            const Point3& b = polygon[e + 1];
            if (std::abs(signed_distance(plane, a)) < kPlaneEpsilon &&
                std::abs(signed_distance(plane, b)) < kPlaneEpsilon &&
                key_of(a) != key_of(b)) {
                boundary_edges.emplace_back(register_point(a), register_point(b));
            }
        }
        if (polygon.size() > 2 &&
            std::abs(signed_distance(plane, polygon.back())) < kPlaneEpsilon &&
            std::abs(signed_distance(plane, polygon[0])) < kPlaneEpsilon &&
            key_of(polygon.back()) != key_of(polygon[0])) {
            boundary_edges.emplace_back(register_point(polygon.back()),
                                        register_point(polygon[0]));
        }

        if (polygon.size() < 3) continue;

        auto emit = [&](const Point3& a, const Point3& b, const Point3& c) {
            const Point3 normal = cross(b - a, c - a);
            if (dot(normal, normal) < 1e-24) return;
            for (const Point3& p : {a, b, c}) {
                output.push_back(p.x);
                output.push_back(p.y);
                output.push_back(p.z);
            }
        };
        for (size_t t = 1; t + 1 < polygon.size(); ++t) {
            emit(polygon[0], polygon[t], polygon[t + 1]);
        }

    }

    if (!boundary_edges.empty()) {
        // Каждое ребро среза приходит от двух соседних граней — с разных
        // сторон. Убираем дубли и строим неориентированный граф контура.
        std::map<std::pair<size_t, size_t>, std::pair<size_t, size_t>> unique_edges;
        for (const auto& edge : boundary_edges) {
            const size_t a = edge.first, b = edge.second;
            unique_edges.emplace(std::make_pair(std::min(a, b), std::max(a, b)),
                                 std::make_pair(a, b));
        }

        std::map<size_t, std::vector<size_t>> adjacency;
        for (const auto& entry : unique_edges) {
            const size_t a = entry.second.first, b = entry.second.second;
            adjacency[a].push_back(b);
            adjacency[b].push_back(a);
        }

        std::set<std::pair<size_t, size_t>> used;
        for (const auto& entry : unique_edges) {
            if (used.count(entry.first) != 0) continue;

            std::vector<size_t> loop{entry.second.first};
            used.insert(entry.first);
            size_t current = entry.second.second;
            size_t guard = 0;
            while (current != loop.front() && guard++ <= unique_edges.size()) {
                loop.push_back(current);
                size_t next = static_cast<size_t>(-1);
                for (size_t neighbor : adjacency[current]) {
                    const auto candidate = std::make_pair(std::min(current, neighbor),
                                                          std::max(current, neighbor));
                    if (used.count(candidate) == 0) {
                        next = neighbor;
                        break;
                    }
                }
                if (next == static_cast<size_t>(-1)) break;
                used.insert(std::make_pair(std::min(current, next),
                                           std::max(current, next)));
                current = next;
            }
            if (current != loop.front() || loop.size() < 3) continue;

            Point3 centroid{0.0, 0.0, 0.0};
            for (size_t id : loop) centroid = centroid + boundary_points[id];
            centroid = centroid * (1.0 / static_cast<double>(loop.size()));

            const Point3 normal{plane.nx, plane.ny, plane.nz};
            for (size_t i = 0; i < loop.size(); ++i) {
                Point3 a = boundary_points[loop[i]];
                Point3 b = boundary_points[loop[(i + 1) % loop.size()]];
                if (dot(cross(a - centroid, b - centroid), normal) < 0.0) {
                    std::swap(a, b);
                }
                const Point3 area = cross(b - centroid, a - centroid);
                if (dot(area, area) < 1e-24) continue;
                for (const Point3& p : {centroid, a, b}) {
                    output.push_back(p.x);
                    output.push_back(p.y);
                    output.push_back(p.z);
                }
            }
        }
    }

    state.triangles = std::move(output);
    return !state.triangles.empty();
}

std::vector<uint64_t> grid_components(const GridState& state) {
    const size_t total = static_cast<size_t>(state.dims[0]) * state.dims[1] * state.dims[2];
    std::vector<uint64_t> labels(total, 0);
    if (state.active.size() < total) return labels;

    const int nx = state.dims[0], ny = state.dims[1];
    uint64_t count = 0;
    std::vector<size_t> queue;
    for (size_t seed = 0; seed < total; ++seed) {
        if (state.active[seed] == 0 || labels[seed] != 0) continue;
        ++count;
        const uint64_t label = count;
        queue.clear();
        queue.push_back(seed);
        labels[seed] = label;
        for (size_t head = 0; head < queue.size(); ++head) {
            const size_t current = queue[head];
            const size_t x = current % static_cast<size_t>(nx);
            const size_t y = (current / static_cast<size_t>(nx)) % static_cast<size_t>(ny);
            const size_t z = current / (static_cast<size_t>(nx) * ny);
            auto visit = [&](size_t n) {
                if (state.active[n] != 0 && labels[n] == 0) {
                    labels[n] = label;
                    queue.push_back(n);
                }
            };
            if (x > 0) visit(current - 1);
            if (x + 1 < static_cast<size_t>(nx)) visit(current + 1);
            if (y > 0) visit(current - static_cast<size_t>(nx));
            if (y + 1 < static_cast<size_t>(ny)) visit(current + static_cast<size_t>(nx));
            if (z > 0) visit(current - static_cast<size_t>(nx) * ny);
            if (z + 1 < static_cast<size_t>(state.dims[2])) {
                visit(current + static_cast<size_t>(nx) * ny);
            }
        }
    }
    return labels;
}

std::vector<uint64_t> print_components(const PrintState& state) {
    const size_t triangles = state.triangles.size() / 9;
    std::vector<uint64_t> parent(triangles);
    for (size_t i = 0; i < triangles; ++i) parent[i] = i;

    auto find = [&](size_t a) {
        while (parent[a] != a) {
            parent[a] = parent[parent[a]];
            a = parent[a];
        }
        return a;
    };
    auto unite = [&](size_t a, size_t b) {
        const size_t ra = find(a), rb = find(b);
        if (ra != rb) parent[rb] = ra;
    };

    std::map<VertexKey, size_t> first_triangle;
    for (size_t t = 0; t < triangles; ++t) {
        for (int corner = 0; corner < 3; ++corner) {
            const size_t offset = t * 9 + corner * 3;
            const VertexKey key = key_of({state.triangles[offset],
                                          state.triangles[offset + 1],
                                          state.triangles[offset + 2]});
            auto inserted = first_triangle.emplace(key, t);
            if (!inserted.second) unite(inserted.first->second, t);
        }
    }

    std::vector<uint64_t> labels(triangles);
    uint64_t count = 0;
    std::map<size_t, uint64_t> roots;
    for (size_t t = 0; t < triangles; ++t) {
        const size_t root = find(t);
        auto inserted = roots.emplace(root, count + 1);
        if (inserted.second) ++count;
        labels[t] = inserted.first->second;
    }
    return labels;
}

} // namespace

void MeshEditor::set_grid(const GridState& state) {
    kind_ = Kind::Grid;
    grid_ = state;
    initial_grid_ = state;
    print_ = PrintState{};
    initial_print_ = PrintState{};
    undo_stack_.clear();
    redo_stack_.clear();
}

void MeshEditor::set_print(const PrintState& state) {
    kind_ = Kind::Print;
    print_ = state;
    initial_print_ = state;
    grid_ = GridState{};
    initial_grid_ = GridState{};
    undo_stack_.clear();
    redo_stack_.clear();
}

void MeshEditor::push_undo() {
    Snapshot snapshot;
    snapshot.kind = kind_;
    snapshot.grid = grid_;
    snapshot.print = print_;
    undo_stack_.push_back(std::move(snapshot));
    if (undo_stack_.size() > kUndoDepth) {
        undo_stack_.erase(undo_stack_.begin());
    }
    redo_stack_.clear();
}

bool MeshEditor::translate(double dx, double dy, double dz) {
    if (kind_ == Kind::None) return false;
    push_undo();
    if (kind_ == Kind::Grid) {
        for_each_grid_point(grid_, [&](float& x, float& y, float& z) {
            x += static_cast<float>(dx);
            y += static_cast<float>(dy);
            z += static_cast<float>(dz);
        });
    } else {
        for_each_print_point(print_, [&](double& x, double& y, double& z) {
            x += dx;
            y += dy;
            z += dz;
        });
    }
    return true;
}

bool MeshEditor::rotate(int axis, double angle_deg) {
    if (kind_ == Kind::None) return false;
    const double angle = angle_deg * 3.14159265358979323846 / 180.0;
    const Point3 center = kind_ == Kind::Grid
                              ? grid_bounds(grid_).center()
                              : print_bounds(print_).center();
    push_undo();
    auto apply = [&](double& x, double& y, double& z) {
        const Point3 rotated = rotate_vector({x - center.x, y - center.y,
                                              z - center.z}, axis, angle);
        x = rotated.x + center.x;
        y = rotated.y + center.y;
        z = rotated.z + center.z;
    };
    if (kind_ == Kind::Grid) {
        for_each_grid_point(grid_, [&](float& x, float& y, float& z) {
            double a = x, b = y, c = z;
            apply(a, b, c);
            x = static_cast<float>(a);
            y = static_cast<float>(b);
            z = static_cast<float>(c);
        });
    } else {
        for_each_print_point(print_, apply);
    }
    return true;
}

bool MeshEditor::scale(double sx, double sy, double sz) {
    if (kind_ == Kind::None || sx <= 0.0 || sy <= 0.0 || sz <= 0.0) return false;
    const Point3 center = kind_ == Kind::Grid
                              ? grid_bounds(grid_).center()
                              : print_bounds(print_).center();
    push_undo();
    auto apply = [&](double& x, double& y, double& z) {
        x = center.x + (x - center.x) * sx;
        y = center.y + (y - center.y) * sy;
        z = center.z + (z - center.z) * sz;
    };
    if (kind_ == Kind::Grid) {
        for_each_grid_point(grid_, [&](float& x, float& y, float& z) {
            double a = x, b = y, c = z;
            apply(a, b, c);
            x = static_cast<float>(a);
            y = static_cast<float>(b);
            z = static_cast<float>(c);
        });
    } else {
        for_each_print_point(print_, apply);
    }
    return true;
}

bool MeshEditor::place_on_table() {
    const Bounds bounds = kind_ == Kind::Grid
                              ? grid_bounds(grid_)
                              : print_bounds(print_);
    if (kind_ == Kind::None || !bounds.valid()) return false;
    return translate(0.0, 0.0, -bounds.low.z);
}

bool MeshEditor::center_xy() {
    const Bounds bounds = kind_ == Kind::Grid
                              ? grid_bounds(grid_)
                              : print_bounds(print_);
    if (kind_ == Kind::None || !bounds.valid()) return false;
    return translate(-bounds.center().x, -bounds.center().y, 0.0);
}

bool MeshEditor::clip(const Plane& plane) {
    if (kind_ == Kind::None) return false;
    const double length = std::sqrt(dot({plane.nx, plane.ny, plane.nz},
                                        {plane.nx, plane.ny, plane.nz}));
    if (length < 1e-12) return false;

    push_undo();
    if (kind_ == Kind::Grid) {
        const size_t blocks = grid_.vertices.size() / 24;
        for (size_t block = 0; block < blocks; ++block) {
            const size_t cell = block < grid_.cell_indices.size()
                                    ? grid_.cell_indices[block] : block;
            if (cell >= grid_.active.size() || grid_.active[cell] == 0) continue;
            Point3 center{0.0, 0.0, 0.0};
            const size_t base = block * 24;
            for (int corner = 0; corner < 8; ++corner) {
                center.x += grid_.vertices[base + corner * 3 + 0] / 8.0;
                center.y += grid_.vertices[base + corner * 3 + 1] / 8.0;
                center.z += grid_.vertices[base + corner * 3 + 2] / 8.0;
            }
            if (signed_distance(plane, center) > 0.0) grid_.active[cell] = 0;
        }
        return true;
    }
    return clip_print(print_, plane);
}

bool MeshEditor::keep_largest_component() {
    if (kind_ == Kind::None) return false;
    push_undo();
    if (kind_ == Kind::Grid) {
        const auto labels = grid_components(grid_);
        if (labels.empty()) return false;
        std::vector<uint64_t> sizes(1, 0);
        for (uint64_t label : labels) {
            if (sizes.size() <= label) sizes.resize(label + 1, 0);
            ++sizes[label];
        }
        if (sizes.size() <= 1) return false;
        uint64_t largest = 1;
        for (size_t i = 2; i < sizes.size(); ++i) {
            if (sizes[i] > sizes[largest]) largest = i;
        }
        for (size_t i = 0; i < labels.size(); ++i) {
            if (labels[i] != largest) grid_.active[i] = 0;
        }
        return true;
    }

    const auto labels = print_components(print_);
    if (labels.empty()) return false;
    std::vector<uint64_t> sizes(1, 0);
    for (uint64_t label : labels) {
        if (sizes.size() <= label) sizes.resize(label + 1, 0);
        ++sizes[label];
    }
    if (sizes.size() <= 1) return false;
    uint64_t largest = 1;
    for (size_t i = 2; i < sizes.size(); ++i) {
        if (sizes[i] > sizes[largest]) largest = i;
    }
    PrintState kept;
    for (size_t t = 0; t < labels.size(); ++t) {
        if (labels[t] != largest) continue;
        kept.triangles.insert(kept.triangles.end(),
                              print_.triangles.begin() + t * 9,
                              print_.triangles.begin() + (t + 1) * 9);
    }
    print_ = std::move(kept);
    return !print_.triangles.empty();
}

bool MeshEditor::remove_small_components(size_t min_size) {
    if (kind_ == Kind::None || min_size == 0) return false;
    push_undo();
    if (kind_ == Kind::Grid) {
        const auto labels = grid_components(grid_);
        if (labels.empty()) return false;
        std::vector<uint64_t> sizes(1, 0);
        for (uint64_t label : labels) {
            if (sizes.size() <= label) sizes.resize(label + 1, 0);
            ++sizes[label];
        }
        for (size_t i = 0; i < labels.size(); ++i) {
            if (sizes[labels[i]] < min_size) grid_.active[i] = 0;
        }
        return true;
    }

    const auto labels = print_components(print_);
    if (labels.empty()) return false;
    std::vector<uint64_t> sizes(1, 0);
    for (uint64_t label : labels) {
        if (sizes.size() <= label) sizes.resize(label + 1, 0);
        ++sizes[label];
    }
    PrintState kept;
    for (size_t t = 0; t < labels.size(); ++t) {
        if (sizes[labels[t]] < min_size) continue;
        kept.triangles.insert(kept.triangles.end(),
                              print_.triangles.begin() + t * 9,
                              print_.triangles.begin() + (t + 1) * 9);
    }
    if (kept.triangles.empty()) return false;
    print_ = std::move(kept);
    return true;
}

bool MeshEditor::smooth(int iterations, double strength) {
    // Сглаживаем только печатный меш: corner-point сетка должна оставаться
    // геометрически точной.
    if (kind_ != Kind::Print || iterations <= 0) return false;
    strength = std::clamp(strength, 0.0, 1.0);
    if (strength <= 0.0) return false;
    const size_t triangle_count = print_.triangles.size() / 9;
    if (triangle_count < 4) return false;

    const size_t corner_count = triangle_count * 3;
    auto& coords = print_.triangles;

    // 1. Свариваем совпадающие вершины: marching tetrahedra выдаёт их
    //    отдельными копиями на каждом треугольнике.
    std::vector<VertexKey> keys(corner_count);
    for (size_t c = 0; c < corner_count; ++c) {
        const size_t i = c * 3;
        keys[c] = key_of({coords[i], coords[i + 1], coords[i + 2]});
    }

    std::vector<size_t> order(corner_count);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        if (keys[a] != keys[b]) return keys[a] < keys[b];
        return a < b;
    });

    std::vector<size_t> vertex_of_corner(corner_count, 0);
    std::vector<Point3> vertices;
    vertices.reserve(corner_count / 2 + 1);
    for (size_t k = 0; k < order.size(); ++k) {
        const bool fresh = (k == 0) || (keys[order[k]] != keys[order[k - 1]]);
        if (fresh) {
            const size_t i = order[k] * 3;
            vertices.push_back({coords[i], coords[i + 1], coords[i + 2]});
        }
        vertex_of_corner[order[k]] = vertices.size() - 1;
    }

    // 2. Список соседей по рёбрам. В watertight-меше каждое ребро общее
    //    ровно для двух треугольников.
    std::vector<std::vector<uint32_t>> neighbors(vertices.size());
    auto add_edge = [&](size_t a, size_t b) {
        neighbors[a].push_back(static_cast<uint32_t>(b));
        neighbors[b].push_back(static_cast<uint32_t>(a));
    };
    for (size_t t = 0; t < triangle_count; ++t) {
        const size_t v0 = vertex_of_corner[t * 3 + 0];
        const size_t v1 = vertex_of_corner[t * 3 + 1];
        const size_t v2 = vertex_of_corner[t * 3 + 2];
        add_edge(v0, v1);
        add_edge(v1, v2);
        add_edge(v2, v0);
    }
    for (auto& list : neighbors) {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }

    // 3. Taubin: проход с положительным весом сглаживает, с отрицательным
    //    компенсирует усадку. Топология не меняется, поэтому watertight
    //    сохраняется по построению.
    auto laplacian_pass = [&](double factor) {
        std::vector<Point3> next(vertices);
        for (size_t v = 0; v < vertices.size(); ++v) {
            const auto& list = neighbors[v];
            if (list.empty()) continue;
            Point3 sum{0.0, 0.0, 0.0};
            for (uint32_t n : list) sum = sum + vertices[n];
            const Point3 average = sum * (1.0 / static_cast<double>(list.size()));
            next[v] = vertices[v] + (average - vertices[v]) * factor;
        }
        vertices.swap(next);
    };

    const double lambda = 0.5 * strength;
    const double mu = -0.53 * strength;
    for (int iteration = 0; iteration < iterations; ++iteration) {
        laplacian_pass(lambda);
        laplacian_pass(mu);
    }

    // 4. Возвращаем координаты в triangle soup.
    push_undo();
    for (size_t c = 0; c < corner_count; ++c) {
        const Point3& p = vertices[vertex_of_corner[c]];
        coords[c * 3 + 0] = p.x;
        coords[c * 3 + 1] = p.y;
        coords[c * 3 + 2] = p.z;
    }
    return true;
}

bool MeshEditor::undo() {
    if (undo_stack_.empty()) return false;
    Snapshot current;
    current.kind = kind_;
    current.grid = grid_;
    current.print = print_;
    redo_stack_.push_back(std::move(current));

    const Snapshot previous = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    kind_ = previous.kind;
    grid_ = previous.grid;
    print_ = previous.print;
    return true;
}

bool MeshEditor::redo() {
    if (redo_stack_.empty()) return false;
    Snapshot current;
    current.kind = kind_;
    current.grid = grid_;
    current.print = print_;
    undo_stack_.push_back(std::move(current));

    const Snapshot next = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    kind_ = next.kind;
    grid_ = next.grid;
    print_ = next.print;
    return true;
}

void MeshEditor::reset() {
    if (kind_ == Kind::None) return;
    push_undo();
    if (kind_ == Kind::Grid) grid_ = initial_grid_;
    else print_ = initial_print_;
}

} // namespace grdecl_editor
