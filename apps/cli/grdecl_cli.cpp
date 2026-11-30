#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "grid_builder/grid_builder.hpp"
#include "parser/deck_validation.hpp"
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

        // Все нужные keyword читаются за один проход по файлу.
        std::vector<std::string> wanted = {"COORD", "ZCORN", "ACTNUM"};
        for (int i = first_keyword; i < argc; ++i) {
            const std::string keyword = argv[i];
            if (std::find(wanted.begin(), wanted.end(), keyword) == wanted.end()) {
                wanted.push_back(keyword);
            }
        }
        std::vector<Parser::KeywordRequest> requests;
        requests.reserve(wanted.size());
        for (const auto& keyword : wanted) {
            Parser::KeywordRequest request;
            request.keyword = keyword;
            requests.push_back(std::move(request));
        }
        parser.parse_keywords(requests);

        std::map<std::string, const std::vector<float>*> by_keyword;
        for (const auto& request : requests) {
            by_keyword[request.keyword] = &request.values;
        }
        const std::vector<float> empty;
        auto values = [&](const std::string& keyword) -> const std::vector<float>& {
            const auto found = by_keyword.find(keyword);
            return found == by_keyword.end() ? empty : *found->second;
        };

        const auto& coords = values("COORD");
        const auto& zcorn = values("ZCORN");
        const auto& actnum = values("ACTNUM");

        std::string size_error;
        if (!grdecl_core::validate_deck_sizes(
                dims, {coords.size(), zcorn.size(), actnum.size()}, size_error)) {
            std::cerr << "Error: " << size_error << " in " << deck_path << '\n';
            return 1;
        }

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
            print_keyword_values(argv[i], values(argv[i]));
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
