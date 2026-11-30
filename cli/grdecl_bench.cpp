#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "grid_builder/grid_builder.hpp"
#include "parser/deck_validation.hpp"
#include "parser/parser.hpp"
#include "print/marching_tetrahedra.hpp"
#include "print/print_pipeline.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double seconds(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double>(to - from).count();
}

// Детерминированная контрольная сумма выходных вершин: позволяет доказать,
// что распараллеливание не изменило результат.
template <class T>
uint64_t checksum(const std::vector<T>& values) {
    uint64_t hash = 1469598103934665603ull; // FNV-1a 64
    for (T value : values) {
        uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(T));
        for (size_t byte = 0; byte < sizeof(T); ++byte) {
            hash ^= (bits >> (byte * 8)) & 0xFFu;
            hash *= 1099511628211ull;
        }
    }
    return hash;
}

void print_usage() {
    std::cerr << "Usage: grdecl_bench <deck.grdecl> [options]\n"
              << "  --property <file>   файл свойства (иначе ищется рядом с deck)\n"
              << "  --keyword <name>    FLUIDS (по умолчанию)\n"
              << "  --code <int>        код свойства (по умолчанию 5)\n"
              << "  --pitch <mm>        шаг XY (по умолчанию 0.25)\n"
              << "  --layer <mm>        шаг Z (по умолчанию равен --pitch)\n"
              << "  --size <mm>         размер модели (по умолчанию 140)\n"
              << "  --grid              измерить только Parser + GridBuilder\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 2;
    }

    const std::string deck = argv[1];
    std::string property;
    std::string keyword = "FLUIDS";
    int code = 5;
    double pitch = 0.25;
    double layer = 0.0;
    double size = 140.0;
    bool grid_only = false;

    for (int i = 2; i < argc; ++i) {
        const std::string flag = argv[i];
        auto next = [&]() -> std::string {
            return i + 1 < argc ? argv[++i] : std::string();
        };
        if (flag == "--property") property = next();
        else if (flag == "--keyword") keyword = next();
        else if (flag == "--code") code = std::stoi(next());
        else if (flag == "--pitch") pitch = std::stod(next());
        else if (flag == "--layer") layer = std::stod(next());
        else if (flag == "--size") size = std::stod(next());
        else if (flag == "--grid") grid_only = true;
        else {
            std::cerr << "Unknown option: " << flag << '\n';
            print_usage();
            return 2;
        }
    }

    std::cout << std::fixed << std::setprecision(3);
    const auto started = Clock::now();

    if (grid_only) {
        Parser parser(deck);
        auto mark = started;
        if (!parser.load()) {
            std::cerr << "cannot load " << deck << '\n';
            return 1;
        }
        auto loaded = Clock::now();
        std::cout << "stage load        " << seconds(started, loaded) << " s\n";

        const auto dims = parser.get_specgrid();
        if (dims.size() != 3) {
            std::cerr << "SPECGRID is missing\n";
            return 1;
        }
        const size_t total = static_cast<size_t>(dims[0]) * dims[1] * dims[2];
        std::vector<Parser::KeywordRequest> requests(3);
        requests[0].keyword = "COORD";
        requests[0].expected_values =
            6ull * (static_cast<size_t>(dims[0]) + 1) * (dims[1] + 1);
        requests[1].keyword = "ZCORN";
        requests[1].expected_values = 8ull * total;
        requests[2].keyword = "ACTNUM";
        requests[2].expected_values = total;
        parser.parse_keywords(requests);
        auto parsed = Clock::now();
        std::cout << "stage parse       " << seconds(loaded, parsed) << " s\n";

        std::string size_error;
        if (!grdecl_core::validate_deck_sizes(
                dims, {requests[0].values.size(), requests[1].values.size(),
                       requests[2].values.size()},
                size_error)) {
            std::cerr << "Error: " << size_error << " in " << deck << '\n';
            return 1;
        }

        const auto mesh = GridBuilder::build_mesh_grid(
            dims, requests[0].values, requests[1].values, requests[2].values);
        auto built = Clock::now();
        std::cout << "stage grid        " << seconds(parsed, built) << " s\n";
        std::cout << "cells             " << mesh.vertices.size() / 24 << '\n';
        std::cout << "checksum          " << checksum(mesh.vertices) << '\n';
        std::cout << "total             " << seconds(started, built) << " s\n";
        return 0;
    }

    if (property.empty()) {
        property = grdecl_print::find_property_file(deck, keyword);
    }
    if (property.empty()) {
        std::cerr << "property file not found; pass --property\n";
        return 1;
    }

    grdecl_print::PrintOptions options;
    options.code = code;
    options.size_mm = size;
    options.pitch_mm = pitch;
    options.layer_pitch_mm = layer;
    options.largest_body_only = true;

    std::string last_stage;
    auto last_change = started;
    options.progress = [&](const char* stage, double) {
        const std::string name(stage);
        if (name == last_stage) return true;
        const auto now = Clock::now();
        if (!last_stage.empty()) {
            std::cout << "stage " << std::left << std::setw(16) << last_stage
                      << seconds(last_change, now) << " s\n";
        }
        last_stage = name;
        last_change = now;
        return true;
    };

    const auto result = grdecl_print::build_print_mesh(deck, property, keyword, options);
    const auto finished = Clock::now();
    if (!result.ok) {
        std::cerr << "FAIL: " << result.error << '\n';
        return 1;
    }
    if (!last_stage.empty()) {
        std::cout << "stage " << std::left << std::setw(16) << last_stage
                  << seconds(last_change, finished) << " s\n";
    }

    const grdecl_print::TriangleMesh mesh{result.vertices};
    const auto validation = grdecl_print::validate_mesh(mesh);
    std::cout << "property          " << result.property_keyword << '\n';
    std::cout << "cells             " << result.selected_cells << '\n';
    std::cout << "grid              " << result.grid_x << 'x' << result.grid_y
              << 'x' << result.grid_z << '\n';
    std::cout << "sampled           " << result.sampled_voxels << '\n';
    std::cout << "bodies            " << result.bodies << '\n';
    std::cout << "triangles         " << result.triangles << '\n';
    std::cout << "volume            " << validation.volume << " mm3\n";
    std::cout << "watertight        " << (validation.watertight ? "yes" : "no") << '\n';
    std::cout << "checksum          " << checksum(result.vertices) << '\n';
    std::cout << "total             " << seconds(started, finished) << " s\n";
    return 0;
}
