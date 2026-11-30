#include <algorithm>
#include <chrono>
#include <clocale>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "parser/deck_validation.hpp"
#include "parser/parser.hpp"

#ifndef GRDECL_SOURCE_DIR
#define GRDECL_SOURCE_DIR "."
#endif

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

void check_equal(const std::vector<float>& actual,
                 const std::vector<float>& expected,
                 const std::string& message) {
    if (actual.size() != expected.size()) {
        std::cerr << "[FAIL] " << message << ": size=" << actual.size()
                  << ", expected=" << expected.size() << '\n';
        ++failures;
        return;
    }
    for (size_t i = 0; i < actual.size(); ++i) {
        if (std::abs(actual[i] - expected[i]) > 1e-5f) {
            std::cerr << "[FAIL] " << message << " at " << i << ": actual="
                      << actual[i] << ", expected=" << expected[i] << '\n';
            ++failures;
            return;
        }
    }
}

void write_file(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        check(false, "cannot write " + path.string());
        return;
    }
    out << content;
}

fs::path make_temp_dir() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() /
                         ("grdecl_parser_test_" + std::to_string(stamp));
    fs::create_directories(dir);
    return dir;
}

void test_synthetic_deck() {
    const fs::path dir = make_temp_dir();
    const fs::path deck = dir / "main.GRDECL";

    write_file(deck,
               "-- VALUES 99 99 /  must be ignored\n"
               "SPECGRID 2 2 1 /\n"
               "VALUES 3*7 2 /\n"
               "DVALUES 1.5D+2 2d-1 /\n"
               "INCLUDE 'inc_a.GRDECL'\n"
               "VALUES 4 /\n"
               "RLE_LAST 5 3* /\n"
               "END\n");

    write_file(dir / "inc_a.GRDECL",
               "AVALUES 1 2 /\n"
               "INCLUDE \"inc_b.GRDECL\"\n");

    // Замыкание: inc_b подключает main обратно. Загрузка не должна зависнуть.
    write_file(dir / "inc_b.GRDECL",
               "BVALUES 8 /\n"
               "INCLUDE 'main.GRDECL'\n");

    Parser parser(deck.string());
    check(parser.load(), "synthetic: load with nested INCLUDE and cycle");

    const auto dims = parser.get_specgrid();
    check_equal(std::vector<float>(dims.begin(), dims.end()), {2, 2, 1},
                "synthetic: SPECGRID");

    check_equal(parser.parse_keyword("VALUES"), {7, 7, 7, 2, 4},
                "synthetic: RLE and repeated sections");
    check_equal(parser.parse_keyword("DVALUES"), {150.0f, 0.2f},
                "synthetic: D/d exponent");
    check_equal(parser.parse_keyword("AVALUES"), {1, 2},
                "synthetic: nested INCLUDE");
    check_equal(parser.parse_keyword("BVALUES"), {8},
                "synthetic: data before cyclic INCLUDE");
    check_equal(parser.parse_keyword("avalues"), {1, 2},
                "synthetic: case-insensitive keyword");
    check_equal(parser.parse_keyword("RLE_LAST"), {5, 5, 5, 5},
                "synthetic: n* repeats previous value");
    check(parser.parse_keyword("MISSING").empty(),
          "synthetic: missing keyword returns empty vector");

    fs::remove_all(dir);
}

void test_streaming_large_rle() {
    const fs::path dir = make_temp_dir();
    const fs::path deck = dir / "large_rle.GRDECL";
    write_file(deck,
               "SPECGRID 2 2 1 /\n"
               "BIG 1000000*3.5 2* /\n");

    Parser parser(deck.string());
    check(parser.load(), "streaming: load");
    check(parser.has_keyword("BIG"), "streaming: has_keyword");
    check(!parser.has_keyword("MISSING"), "streaming: missing has_keyword");

    const auto values = parser.parse_keyword("BIG");
    check(values.size() == 1000002, "streaming: 1M RLE values expanded");
    if (values.size() == 1000002) {
        check(values.front() == 3.5f, "streaming: RLE first value");
        check(values[500000] == 3.5f, "streaming: RLE middle value");
        check(values[1000000] == 3.5f, "streaming: n* repeats previous value");
        check(values.back() == 3.5f, "streaming: RLE last value");
    }

    // Повторный разбор после load() должен давать тот же результат:
    // исходники читаются заново, а не из однажды собранной строки.
    const auto again = parser.parse_keyword("BIG");
    check(again.size() == values.size(), "streaming: repeated parse size");

    fs::remove_all(dir);
}

void test_ach_actnum() {
    const fs::path deck =
        fs::path(GRDECL_SOURCE_DIR) / "ach" / "ach.GRDECL";
    if (!fs::exists(deck)) {
        std::cout << "[SKIP] " << deck << " not found\n";
        return;
    }

    Parser parser(deck.string());
    if (!parser.load()) {
        check(false, "ach: parser.load()");
        return;
    }

    const auto actnum = parser.parse_keyword("ACTNUM");
    check(actnum.size() == 174u * 240u * 34u, "ach: ACTNUM size after RLE");
    if (actnum.size() == 174u * 240u * 34u) {
        const size_t active = static_cast<size_t>(std::count_if(
            actnum.begin(), actnum.end(),
            [](float value) { return value >= 0.5f; }));
        check(active == 466936, "ach: active cell count");
        std::cout << "[INFO] ach: ACTNUM expanded to " << actnum.size()
                  << " values, active=" << active << '\n';
    }
}

void test_locale_independent_numbers() {
    const char* current = std::setlocale(LC_NUMERIC, nullptr);
    const std::string saved = current != nullptr ? current : "C";

    // В GUI Qt ставит системный LC_NUMERIC. Проверяем парсер под локалью,
    // где разделитель — запятая: десятичная точка из GRDECL должна читаться.
    bool comma_locale = false;
    for (const char* name : {"ru_RU.UTF-8", "ru_RU.utf8",
                             "de_DE.UTF-8", "de_DE.utf8"}) {
        if (std::setlocale(LC_NUMERIC, name) != nullptr) {
            comma_locale = true;
            break;
        }
    }
    if (!comma_locale) {
        std::cout << "[SKIP] comma-decimal locale is not available\n";
        std::setlocale(LC_NUMERIC, saved.c_str());
        return;
    }

    const fs::path dir = make_temp_dir();
    const fs::path deck = dir / "locale.GRDECL";
    write_file(deck,
               "SPECGRID 1 1 1 /\n"
               "COORD 3348.459473 10116.41962 -17022.4984 /\n"
               "ZCORN 1.5D+2 2d-1 /\n");

    Parser parser(deck.string());
    check(parser.load(), "locale: load");
    check_equal(parser.parse_keyword("COORD"),
                {3348.459473f, 10116.41962f, -17022.4984f},
                "locale: dot decimals with comma locale");
    check_equal(parser.parse_keyword("ZCORN"), {150.0f, 0.2f},
                "locale: D exponent with comma locale");

    // Точная регрессия пользовательского бага: 204 вместо 253050.
    const fs::path ach = fs::path(GRDECL_SOURCE_DIR) / "ach" / "ach.GRDECL";
    if (fs::exists(ach)) {
        Parser ach_parser(ach.string());
        if (ach_parser.load()) {
            check(ach_parser.parse_keyword("COORD").size() == 253050,
                  "locale: ach COORD size with comma locale");
        } else {
            check(false, "locale: ach parser.load()");
        }
    }

    fs::remove_all(dir);
    std::setlocale(LC_NUMERIC, saved.c_str());
}

void test_deck_validation() {
    const std::vector<int> dims = {2, 2, 2}; // 8 ячеек, 9 пилларов
    std::string error;

    check(grdecl_core::validate_deck_sizes(
              dims, {6ull * 9, 8ull * 8, 8}, error),
          "validation: correct COORD/ZCORN/ACTNUM sizes");
    check(error.empty(), "validation: no error for correct sizes");

    check(!grdecl_core::validate_deck_sizes(
              dims, {6ull * 9, 8ull * 8 - 1, 8}, error),
          "validation: truncated ZCORN rejected");
    check(error.find("ZCORN") != std::string::npos &&
              error.find("expected 64") != std::string::npos &&
              error.find("got 63") != std::string::npos,
          "validation: ZCORN error contains exact numbers (" + error + ")");

    // Отсутствующий ACTNUM допустим — обычная сетка считает все ячейки активными.
    check(grdecl_core::validate_deck_sizes(dims, {6ull * 9, 8ull * 8, 0}, error),
          "validation: missing ACTNUM is allowed");
    check(!grdecl_core::validate_deck_sizes(
              dims, {6ull * 9, 8ull * 8, 7}, error),
          "validation: short ACTNUM rejected");

    check(!grdecl_core::validate_deck_sizes({0, 2, 2}, {0, 0, 0}, error),
          "validation: non-positive SPECGRID rejected");
    check(!grdecl_core::validate_deck_sizes({}, {0, 0, 0}, error),
          "validation: missing SPECGRID rejected");

    check(grdecl_core::validate_property_size(dims, 8, "FLUIDS", "props.GRDECL",
                                              error),
          "validation: correct property size");
    check(!grdecl_core::validate_property_size(dims, 7, "FLUIDS",
                                               "C:\\decks\\props.GRDECL", error),
          "validation: short property rejected");
    check(error.find("FLUIDS") != std::string::npos &&
              error.find("props.GRDECL") != std::string::npos &&
              error.find("expected 8") != std::string::npos,
          "validation: property error names keyword and file (" + error + ")");
}

} // namespace

int main() {
    test_synthetic_deck();
    test_deck_validation();
    test_streaming_large_rle();
    test_ach_actnum();
    test_locale_independent_numbers();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All parser checks passed\n";
    return 0;
}
