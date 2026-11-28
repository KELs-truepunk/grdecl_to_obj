#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "grid_builder/grid_builder.hpp"
#include "parser/parser.hpp"

namespace {

void print_keyword_values(const std::string& keyword,
                          const std::vector<float>& values) {
    std::cout << keyword << ": " << values.size() << " values";
    if (!values.empty()) {
        const auto minmax = std::minmax_element(values.begin(), values.end());
        std::cout << ", min=" << *minmax.first << ", max=" << *minmax.second;
        std::cout << ", first=[";
        const size_t limit = std::min<size_t>(10, values.size());
        for (size_t i = 0; i < limit; ++i) {
            if (i != 0) std::cout << ", ";
            std::cout << values[i];
        }
        std::cout << (values.size() > limit ? ", ..." : "") << ']';
    }
    std::cout << '\n';
}

void print_bounds(const std::vector<float>& vertices) {
    if (vertices.empty()) return;
    float min[3] = {1e30f, 1e30f, 1e30f};
    float max[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
        for (int axis = 0; axis < 3; ++axis) {
            min[axis] = std::min(min[axis], vertices[i + axis]);
            max[axis] = std::max(max[axis], vertices[i + axis]);
        }
    }
    std::cout << std::setprecision(6) << "bounds:";
    const char* names[3] = {"x", "y", "z"};
    for (int axis = 0; axis < 3; ++axis) {
        std::cout << ' ' << names[axis] << "=[" << min[axis] << ", "
                  << max[axis] << ']';
    }
    std::cout << '\n';
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) {
            std::cerr << "Usage: grdecl_cli <deck.grdecl> [--no-mesh] [keyword]...\n";
            return 2;
        }

        bool no_mesh = false;
        int first_keyword = 2;
        if (argc > 2 && std::string(argv[2]) == "--no-mesh") {
            no_mesh = true;
            first_keyword = 3;
        }

        const std::string deck_path = argv[1];
        Parser parser(deck_path);
        if (!parser.load()) {
            std::cerr << "Failed to load " << deck_path << '\n';
            return 1;
        }

        const auto dims = parser.get_specgrid();
        if (dims.size() != 3) {
            std::cerr << "SPECGRID is missing in " << deck_path << '\n';
            return 1;
        }
        std::cout << "SPECGRID: " << dims[0] << " x " << dims[1] << " x " << dims[2]
                  << '\n';

        // Разбираем каждый keyword один раз: на больших decks повторный
        // parse_keyword("ZCORN") удваивает пиковую память.
        const auto coords = parser.parse_keyword("COORD");
        const auto zcorn = parser.parse_keyword("ZCORN");
        const auto actnum = parser.parse_keyword("ACTNUM");
        print_keyword_values("COORD", coords);
        print_keyword_values("ZCORN", zcorn);
        print_keyword_values("ACTNUM", actnum);
        if (!actnum.empty()) {
            const size_t active = static_cast<size_t>(std::count_if(
                actnum.begin(), actnum.end(),
                [](float value) { return value >= 0.5f; }));
            std::cout << "active cells: " << active << '\n';
        }

        for (int i = first_keyword; i < argc; ++i) {
            const std::string keyword = argv[i];
            if (keyword == "COORD") {
                print_keyword_values(keyword, coords);
            } else if (keyword == "ZCORN") {
                print_keyword_values(keyword, zcorn);
            } else if (keyword == "ACTNUM") {
                print_keyword_values(keyword, actnum);
            } else {
                print_keyword_values(keyword, parser.parse_keyword(keyword));
            }
        }

        if (no_mesh) return 0;
        if (coords.empty() || zcorn.empty()) {
            std::cerr << "COORD or ZCORN is missing\n";
            return 1;
        }

        const auto mesh = GridBuilder::build_mesh_grid(dims, coords, zcorn, actnum);
        std::cout << "mesh: " << mesh.vertices.size() / 24 << " cells, "
                  << mesh.vertices.size() / 3 << " vertices\n";
        print_bounds(mesh.vertices);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
