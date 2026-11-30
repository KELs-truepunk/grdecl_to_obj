#include "parser/parser.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

namespace {

constexpr int kMaxIncludeDepth = 64;
// Ограничение защиты от ошибочного RLE. 500M float ≈ 2 ГБ — больше
// реальных GRDECL-массивов; при превышении лучше явная ошибка, чем тихое
// обрезание данных.
constexpr size_t kMaxValues = 500'000'000;

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

void strip_comment(std::string& line) {
    const auto pos = line.find("--");
    if (pos != std::string::npos) line.erase(pos);
}

bool is_space(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

std::string_view next_token(std::string_view line, size_t& pos) {
    while (pos < line.size() && is_space(line[pos])) ++pos;
    if (pos >= line.size()) return {};
    const size_t begin = pos;
    while (pos < line.size() && !is_space(line[pos])) ++pos;
    return line.substr(begin, pos - begin);
}

std::string lower_string(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (char c : text) {
        result.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(c))));
    }
    return result;
}

bool iequals(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) return false;
    for (size_t i = 0; i < left.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(left[i]);
        const unsigned char b = static_cast<unsigned char>(right[i]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

std::string extract_quoted(std::string_view text) {
    const size_t begin = text.find_first_of("'\"");
    if (begin == std::string_view::npos) return {};
    const char quote = text[begin];
    const size_t end = text.find(quote, begin + 1);
    if (end == std::string_view::npos) return {};
    return std::string(text.substr(begin + 1, end - begin - 1));
}

bool parse_size(std::string_view text, size_t& out) {
    if (text.empty()) return false;
    size_t i = 0;
    if (text[i] == '+') ++i;
    if (i >= text.size()) return false;

    size_t value = 0;
    const size_t max = std::numeric_limits<size_t>::max();
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (c < '0' || c > '9') return false;
        const size_t digit = static_cast<size_t>(c - '0');
        if (value > (max - digit) / 10) return false;
        value = value * 10 + digit;
    }
    out = value;
    return true;
}

bool parse_int(std::string_view text, int& out) {
    if (text.empty()) return false;
    size_t i = 0;
    bool negative = false;
    if (text[i] == '+' || text[i] == '-') {
        negative = text[i] == '-';
        ++i;
    }
    if (i >= text.size()) return false;

    unsigned long long value = 0;
    const unsigned long long max = negative
        ? static_cast<unsigned long long>(INT_MAX) + 1ULL
        : static_cast<unsigned long long>(INT_MAX);
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (c < '0' || c > '9') return false;
        const unsigned long long digit = static_cast<unsigned long long>(c - '0');
        if (value > (max - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (negative) {
        out = value == static_cast<unsigned long long>(INT_MAX) + 1ULL
                  ? INT_MIN
                  : -static_cast<int>(value);
    } else {
        out = static_cast<int>(value);
    }
    return true;
}

// std::pow на каждом из 11M чисел ZCORN заметно дороже, чем таблица:
// показатель почти всегда в диапазоне [-6, 6], но таблица дешевле и там.
double pow10(int exponent) {
    constexpr int kMin = -308, kMax = 308;
    static const std::array<double, kMax - kMin + 1> table = [] {
        std::array<double, kMax - kMin + 1> values{};
        for (int i = kMin; i <= kMax; ++i) {
            values[static_cast<size_t>(i - kMin)] = std::pow(10.0, i);
        }
        return values;
    }();
    if (exponent >= kMin && exponent <= kMax) {
        return table[static_cast<size_t>(exponent - kMin)];
    }
    return exponent < kMin ? 0.0 : std::numeric_limits<double>::infinity();
}

// ECLIPSE использует Fortran-экспоненту: 1.5D+2 == 1.5E+2.
// Разбор вручную не зависит от LC_NUMERIC (Qt ставит ru_RU, где разделитель
// — запятая) и не создаёт std::string на каждое число.
bool parse_float(std::string_view text, float& out) {
    if (text.empty()) return false;

    size_t i = 0;
    bool negative = false;
    if (text[i] == '+' || text[i] == '-') {
        negative = text[i] == '-';
        ++i;
    }

    double mantissa = 0.0;
    int digits = 0;
    for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i) {
        mantissa = mantissa * 10.0 + static_cast<double>(text[i] - '0');
        ++digits;
    }

    int fraction_digits = 0;
    if (i < text.size() && text[i] == '.') {
        ++i;
        for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i) {
            mantissa = mantissa * 10.0 + static_cast<double>(text[i] - '0');
            ++fraction_digits;
            ++digits;
        }
    }
    if (digits == 0 || !std::isfinite(mantissa)) return false;

    int exponent = 0;
    if (i < text.size() &&
        (text[i] == 'e' || text[i] == 'E' || text[i] == 'd' || text[i] == 'D')) {
        ++i;
        bool exponent_negative = false;
        if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
            exponent_negative = text[i] == '-';
            ++i;
        }
        int exponent_value = 0;
        bool has_exponent_digits = false;
        for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i) {
            has_exponent_digits = true;
            // 1e6 достаточно: всё, что больше, в float всё равно бесконечность.
            if (exponent_value < 1'000'000) {
                exponent_value = exponent_value * 10 + (text[i] - '0');
            }
        }
        if (!has_exponent_digits) return false;
        exponent = exponent_negative ? -exponent_value : exponent_value;
    }

    if (i != text.size()) return false;

    const long long decimal_exponent =
        static_cast<long long>(exponent) - fraction_digits;
    if (decimal_exponent > 308) return false;  // float всё равно переполнится.
    double value = mantissa * pow10(static_cast<int>(decimal_exponent));
    if (negative) value = -value;
    if (!std::isfinite(value)) return false;

    out = static_cast<float>(value);
    return std::isfinite(out);
}

std::string path_key(const fs::path& path) {
    std::error_code ec;
    const fs::path absolute = fs::absolute(path, ec);
    if (ec) return path.string();
    return absolute.lexically_normal().string();
}

// Возвращает true, если callback попросил остановить обход.
template <class Ranges, class Callback>
bool for_each_token(const Ranges& files,
                    std::string_view keyword,
                    Callback&& callback,
                    const std::function<bool()>& cancelled = {}) {
    bool in_section = false;
    size_t token_count = 0;

    for (const auto& source : files) {
        std::ifstream file(source.path, std::ios::binary);
        if (!file.is_open()) continue;

        std::string line;
        size_t line_number = 1;
        while (line_number < source.end_line && std::getline(file, line)) {
            if (line_number >= source.begin_line) {
                strip_comment(line);
                const std::string_view view(line);
                size_t pos = 0;

                if (!in_section) {
                    const std::string_view first = next_token(view, pos);
                    if (first.empty() || !iequals(first, keyword)) {
                        ++line_number;
                        continue;
                    }
                    in_section = true;
                }

                while (true) {
                    const std::string_view token = next_token(view, pos);
                    if (token.empty()) break;
                    if (token == "/") {
                        in_section = false;
                        break;
                    }
                    if (cancelled && (++token_count % 4096 == 0) && cancelled()) {
                        throw grdecl_core::Cancelled();
                    }
                    if (callback(token)) return true;
                }
            }
            ++line_number;
        }
    }
    return false;
}

} // namespace

Parser::Parser(const std::string& path) : file_path(path) {}

bool Parser::load() {
    source_files_.clear();
    std::set<std::string> visited;
    const bool ok = collect_source_files(file_path, source_files_, visited, 0);
    // Callback может прервать чтение на любой строке INCLUDE-разбора.
    if (progress_ && !progress_("load", 1.0)) throw grdecl_core::Cancelled();
    return ok;
}

bool Parser::collect_source_files(const std::string& current_path,
                                  std::vector<SourceRange>& out,
                                  std::set<std::string>& visited,
                                  int depth) {
    if (depth > kMaxIncludeDepth) {
        std::cerr << "Error: INCLUDE nesting too deep at " << current_path << '\n';
        return false;
    }

    fs::path path(current_path);
    std::error_code ec;
    const fs::path absolute = fs::absolute(path, ec);
    if (!ec) path = absolute.lexically_normal();
    const std::string key = path_key(path);

    if (visited.count(key) != 0) {
        std::cerr << "Warning: skipping cyclic INCLUDE: " << current_path << '\n';
        return true;
    }
    visited.insert(key);

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file " << current_path << '\n';
        visited.erase(key);
        return false;
    }

    const fs::path current_dir = path.parent_path();
    const std::string current = path.string();
    auto append_current = [&](size_t begin, size_t end) {
        if (begin >= end) return;
        // Склеиваем соседние фрагменты одного файла, чтобы не открывать
        // его повторно без необходимости.
        if (!out.empty() && out.back().path == current &&
            out.back().end_line == begin) {
            out.back().end_line = end;
        } else {
            out.push_back({current, begin, end});
        }
    };

    bool pending = false;
    size_t segment_start = 1;
    size_t line_number = 1;
    std::string line;
    for (; std::getline(file, line); ++line_number) {
        const size_t current_line = line_number;
        if (progress_ && (line_number % 4096 == 0) &&
            !progress_("load", 0.0)) {
            throw grdecl_core::Cancelled();
        }
        strip_comment(line);
        const std::string content = trim(line);
        if (content.empty()) continue;

        std::istringstream tokens(content);
        std::string first;
        tokens >> first;

        if (iequals(first, "INCLUDE")) {
            if (pending) {
                append_current(segment_start, current_line);
                pending = false;
            }

            std::string filename = extract_quoted(content);
            if (filename.empty()) {
                std::string token;
                if (tokens >> token && token != "/") filename = token;
            }
            if (filename.empty() && std::getline(file, line)) {
                ++line_number; // имя файла может быть на следующей строке
                strip_comment(line);
                std::istringstream next_tokens(trim(line));
                std::string token;
                if (next_tokens >> token) {
                    filename = extract_quoted(token);
                    if (filename.empty() && token != "/") filename = token;
                }
            }
            if (filename.empty()) {
                std::cerr << "Warning: malformed INCLUDE in " << current_path << '\n';
                continue;
            }

            const fs::path include_path = current_dir / fs::path(filename);
            if (!collect_source_files(include_path.string(), out, visited,
                                      depth + 1)) {
                std::cerr << "Warning: Failed to include file: " << include_path << '\n';
            }
            // Следующая строка с данными создаст новый фрагмент.
            continue;
        }

        if (!pending) {
            pending = true;
            segment_start = current_line;
        }
    }
    if (pending) append_current(segment_start, line_number);

    visited.erase(key);
    return true;
}

std::vector<int> Parser::get_specgrid() const {
    std::vector<int> dims;
    for_each_token(source_files_, "SPECGRID", [&](std::string_view token) {
        if (dims.size() == 3) return true;
        int value = 0;
        if (parse_int(token, value)) dims.push_back(value);
        return dims.size() == 3;
    });
    return dims;
}

bool Parser::has_keyword(const std::string& keyword) const {
    bool found = false;
    for_each_token(source_files_, keyword, [&](std::string_view) {
        found = true;
        return true;
    });
    return found;
}

std::vector<float> Parser::parse_keyword(const std::string& keyword) const {
    std::vector<float> data;
    float previous = 0.0f;
    bool have_previous = false;
    const size_t limit = std::min(kMaxValues, data.max_size());
    auto check_limit = [&](size_t count) {
        if (count > limit - data.size()) {
            throw std::runtime_error(
                "RLE value limit reached in keyword " + keyword +
                " (limit " + std::to_string(limit) + " values)");
        }
    };

    const std::string stage = "parse " + keyword;
    auto cancelled = [&]() {
        if (!progress_) return false;
        const double fraction = progress_expected_ > 0
            ? std::min(1.0, static_cast<double>(data.size()) /
                                static_cast<double>(progress_expected_))
            : 0.0;
        return !progress_(stage.c_str(), fraction);
    };

    for_each_token(source_files_, keyword, [&](std::string_view raw) {
        const size_t star = raw.find('*');

        if (star == std::string_view::npos) {
            float value = 0.0f;
            if (!parse_float(raw, value)) return false;
            check_limit(1);
            data.push_back(value);
            previous = value;
            have_previous = true;
            return false;
        }

        size_t count = 0;
        if (!parse_size(raw.substr(0, star), count) || count == 0) return false;

        const std::string_view value_token = raw.substr(star + 1);
        float value = previous;
        if (!value_token.empty()) {
            if (!parse_float(value_token, value)) return false;
        } else if (!have_previous) {
            return false;
        }

        check_limit(count);
        data.insert(data.end(), count, value);
        previous = value;
        have_previous = true;
        return false;
    }, cancelled);

    if (progress_) {
        // Даже короткий keyword должен показать 100% в своём этапе.
        const double fraction = progress_expected_ > 0
            ? std::min(1.0, static_cast<double>(data.size()) /
                                static_cast<double>(progress_expected_))
            : 1.0;
        if (!progress_(stage.c_str(), fraction)) throw grdecl_core::Cancelled();
    }
    return data;
}

// Один проход по всем секциям сразу. Состояние RLE (!) хранится отдельно для
// каждого keyword: в GRDECL `n*` означает «повторить предыдущее значение
// именно этого массива», а не предыдущего токена другого раздела.
bool Parser::parse_keywords(
    std::vector<KeywordRequest>& requests,
    const grdecl_core::ProgressCallback& progress) const {
    if (requests.empty()) return false;

    struct State {
        KeywordRequest* request;
        float previous = 0.0f;
        bool have_previous = false;
    };

    std::vector<State> states;
    states.reserve(requests.size());
    std::map<std::string, std::vector<size_t>> by_keyword;
    for (size_t i = 0; i < requests.size(); ++i) {
        requests[i].values.clear();
        states.push_back({&requests[i], 0.0f, false});
        by_keyword[lower_string(requests[i].keyword)].push_back(i);
    }

    auto append_token = [](State& state, std::string_view raw) {
        auto& values = state.request->values;
        const size_t limit = std::min(kMaxValues, values.max_size());
        auto check_limit = [&](size_t count) {
            if (count > limit - values.size()) {
                throw std::runtime_error(
                    "RLE value limit reached in keyword " +
                    state.request->keyword + " (limit " +
                    std::to_string(limit) + " values)");
            }
        };

        const size_t star = raw.find('*');
        if (star == std::string_view::npos) {
            float value = 0.0f;
            if (!parse_float(raw, value)) return;
            check_limit(1);
            values.push_back(value);
            state.previous = value;
            state.have_previous = true;
            return;
        }

        size_t count = 0;
        if (!parse_size(raw.substr(0, star), count) || count == 0) return;
        const std::string_view value_token = raw.substr(star + 1);
        float value = state.previous;
        if (!value_token.empty()) {
            if (!parse_float(value_token, value)) return;
        } else if (!state.have_previous) {
            return;
        }
        check_limit(count);
        values.insert(values.end(), count, value);
        state.previous = value;
        state.have_previous = true;
    };

    size_t token_count = 0;
    bool found_any = false;
    for (const auto& source : source_files_) {
        std::ifstream file(source.path, std::ios::binary);
        if (!file.is_open()) continue;

        std::string line;
        size_t line_number = 1;
        std::vector<size_t> active;
        while (line_number < source.end_line && std::getline(file, line)) {
            const size_t current_line = line_number++;
            if (current_line < source.begin_line) continue;
            strip_comment(line);
            const std::string_view view(line);
            size_t pos = 0;

            if (active.empty()) {
                const std::string_view first = next_token(view, pos);
                if (first.empty()) continue;
                const auto found = by_keyword.find(lower_string(first));
                if (found == by_keyword.end()) continue;
                active = found->second;
                found_any = true;
            }

            while (true) {
                const std::string_view token = next_token(view, pos);
                if (token.empty()) break;
                if (token == "/") {
                    active.clear();
                    break;
                }
                for (size_t index : active) {
                    State& state = states[index];
                    if (progress && (++token_count % 4096 == 0)) {
                        const size_t expected = state.request->expected_values;
                        const double fraction = expected > 0
                            ? std::min(1.0, static_cast<double>(
                                  state.request->values.size()) /
                                  static_cast<double>(expected))
                            : 0.0;
                        const std::string stage = "parse " + state.request->keyword;
                        if (!progress(stage.c_str(), fraction)) {
                            throw grdecl_core::Cancelled();
                        }
                    }
                    append_token(state, token);
                }
            }
        }
    }

    if (progress) {
        for (const State& state : states) {
            if (state.request->expected_values == 0) continue;
            const std::string stage = "parse " + state.request->keyword;
            if (!progress(stage.c_str(), 1.0)) {
                throw grdecl_core::Cancelled();
            }
        }
    }
    return found_any;
}
