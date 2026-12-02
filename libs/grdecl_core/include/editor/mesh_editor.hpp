#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace grdecl_editor {

struct GridState {
    std::vector<int> dims;
    std::vector<float> vertices;  // 24 числа (8 точек) на активную ячейку
    std::vector<float> scalars;
    std::vector<uint8_t> active;  // по одной метке на ячейку полной сетки
    // Какому номеру ячейки полной сетки соответствует блок из 8 вершин.
    std::vector<size_t> cell_indices;
};

struct PrintState {
    std::vector<double> triangles; // 9 чисел на треугольник, миллиметры
};

struct Plane {
    double nx = 0.0, ny = 0.0, nz = 1.0;
    double d = 0.0;
};

// Редактор работает с обычной сеткой и с печатным triangle-мешем.
// Каждая операция сохраняет снимок для undo/redo (глубина 10).
class MeshEditor {
public:
    enum class Kind { None, Grid, Print };

    void set_grid(const GridState& state);
    void set_print(const PrintState& state);

    Kind kind() const { return kind_; }
    const GridState& grid() const { return grid_; }
    const PrintState& print() const { return print_; }

    bool translate(double dx, double dy, double dz);
    // axis: 0 — X, 1 — Y, 2 — Z; вращение вокруг центра габаритного ящика.
    bool rotate(int axis, double angle_deg);
    bool scale(double sx, double sy, double sz);
    bool place_on_table(); // минимальный Z становится нулём
    bool center_xy();

    // Оставляем полупространство nx*x + ny*y + nz*z <= d.
    bool clip(const Plane& plane);
    bool keep_largest_component();
    bool remove_small_components(size_t min_size);

    // Taubin-сглаживание печатного меша: вершины двигаются к среднему соседей,
    // топология и watertight не меняются. strength — 0..1.
    bool smooth(int iterations, double strength);

    bool undo();
    bool redo();
    void reset();
    bool can_undo() const { return !undo_stack_.empty(); }
    bool can_redo() const { return !redo_stack_.empty(); }

private:
    struct Snapshot {
        Kind kind = Kind::None;
        GridState grid;
        PrintState print;
    };

    Kind kind_ = Kind::None;
    GridState grid_;
    PrintState print_;
    GridState initial_grid_;
    PrintState initial_print_;
    std::vector<Snapshot> undo_stack_;
    std::vector<Snapshot> redo_stack_;

    void push_undo();
};

} // namespace grdecl_editor
