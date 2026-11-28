#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "grid_builder/grid_builder.hpp"
#include "parser/parser.hpp"

namespace {

void print_keyword(const Parser& parser, const std::string& keyword) {
    const auto values = parser.parse_keyword(keyword);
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
    if (argc < 2) {
        std::cerr << "Usage: grdecl_cli <deck.grdecl> [keyword]...\n";
        return 2;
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

    for (int i = 2; i < argc; ++i) {
        print_keyword(parser, argv[i]);
    }

    const auto coords = parser.parse_keyword("COORD");
    const auto zcorn = parser.parse_keyword("ZCORN");
    const auto actnum = parser.parse_keyword("ACTNUM");

    print_keyword(parser, "COORD");
    print_keyword(parser, "ZCORN");
    print_keyword(parser, "ACTNUM");

    if (coords.empty() || zcorn.empty()) {
        std::cerr << "COORD or ZCORN is missing\n";
        return 1;
    }

    const auto mesh = GridBuilder::build_mesh_grid(dims, coords, zcorn, actnum);
    std::cout << "mesh: " << mesh.vertices.size() / 24 << " cells, "
              << mesh.vertices.size() / 3 << " vertices\n";
    print_bounds(mesh.vertices);
    return 0;
}
