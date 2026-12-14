// Экспорт печатной модели из GRDECL без Qt/VTK и без Petrel.
// Это «пакетный» аналог кнопки «Построить» + «Сохранить» в плагине.
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

#include "print/marching_tetrahedra.hpp"
#include "print/mesh_exporters.hpp"
#include "print/print_pipeline.hpp"
#include "print/stl_writer.hpp"

namespace fs = std::filesystem;

namespace {

struct Args {
    std::string deck;
    std::string output;
    std::string property;
    std::string keyword = "FLUIDS";
    int code = 5;
    bool all_cells = false;
    double size_mm = 140.0;
    double pitch_mm = 0.25;
    double layer_pitch_mm = 0.0; // 0 — как pitch_mm
    double vertical_scale = 1.0;
    bool largest_body_only = true;
};

void usage() {
    std::cerr
        << "Usage: grdecl_export <deck.grdecl> <out.stl|obj|ply> [options]\n"
        << "  --property <file>    файл свойства (иначе ищется рядом с deck)\n"
        << "  --keyword <name>     FLUIDS (по умолчанию)\n"
        << "  --code <int>         код свойства (по умолчанию 5)\n"
        << "  --all                печатать все активные ячейки (ACTNUM);\n"
        << "                       свойство и код не используются\n"
        << "  --size <mm>          размер модели (по умолчанию 140)\n"
        << "  --pitch <mm>         шаг XY (по умолчанию 0.25)\n"
        << "  --layer <mm>         шаг Z (по умолчанию 0 = как XY)\n"
        << "  --vertical <scale>   вертикальный масштаб (по умолчанию 1)\n"
        << "  --all-bodies         не отсекать мелкие связные тела\n";
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

Args parse(int argc, char** argv) {
    if (argc < 3) throw std::runtime_error("deck and output path are required");
    Args args;
    args.deck = argv[1];
    args.output = argv[2];

    for (int i = 3; i < argc; ++i) {
        const std::string flag = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("missing value for " + flag);
            return argv[++i];
        };
        if (flag == "--property") args.property = next();
        else if (flag == "--keyword") args.keyword = next();
        else if (flag == "--code") args.code = std::stoi(next());
        else if (flag == "--all") args.all_cells = true;
        else if (flag == "--size") args.size_mm = std::stod(next());
        else if (flag == "--pitch") args.pitch_mm = std::stod(next());
        else if (flag == "--layer") args.layer_pitch_mm = std::stod(next());
        else if (flag == "--vertical") args.vertical_scale = std::stod(next());
        else if (flag == "--all-bodies") args.largest_body_only = false;
        else throw std::runtime_error("unknown option: " + flag);
    }

    const std::string ext = lower(fs::path(args.output).extension().string());
    if (ext != ".stl" && ext != ".obj" && ext != ".ply") {
        throw std::runtime_error("output must be .stl, .obj or .ply");
    }
    if (args.size_mm <= 0.0 || args.pitch_mm <= 0.0 ||
        args.layer_pitch_mm < 0.0 || args.vertical_scale <= 0.0) {
        throw std::runtime_error("size, pitch and vertical scale must be positive");
    }
    return args;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const Args args = parse(argc, argv);

        std::string property = args.property;
        if (!args.all_cells && property.empty()) {
            property = grdecl_print::find_property_file(args.deck, args.keyword);
        }
        if (!args.all_cells && property.empty()) {
            std::cerr << "property file not found; pass --property or use --all\n";
            return 1;
        }

        grdecl_print::PrintOptions options;
        options.code = args.code;
        options.all_cells = args.all_cells;
        options.size_mm = args.size_mm;
        options.pitch_mm = args.pitch_mm;
        options.layer_pitch_mm = args.layer_pitch_mm;
        options.vertical_scale = args.vertical_scale;
        options.largest_body_only = args.largest_body_only;

        const auto result = grdecl_print::build_print_mesh(
            args.deck, property, args.keyword, options);
        if (!result.ok) {
            std::cerr << "FAIL: " << result.error << '\n';
            return 1;
        }

        const grdecl_print::TriangleMesh mesh{result.vertices};
        const std::string ext = lower(fs::path(args.output).extension().string());
        bool written = false;
        if (ext == ".stl") written = grdecl_print::write_binary_stl(args.output, mesh);
        else if (ext == ".obj") written = grdecl_print::write_obj(args.output, mesh);
        else written = grdecl_print::write_ply(args.output, mesh);

        if (!written || !fs::exists(args.output)) {
            std::cerr << "FAIL: cannot write " << args.output << '\n';
            return 1;
        }

        std::cout << "saved " << result.triangles << " triangles -> " << args.output
                  << " (" << fs::file_size(args.output) << " bytes)\n";
        if (result.all_cells) {
            std::cout << "all active cells, cells " << result.selected_cells << '\n';
        } else {
            std::cout << "property " << result.property_keyword << ", code "
                      << args.code << ", cells " << result.selected_cells << '\n';
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        usage();
        return 2;
    }
}
