#include "parser/parser.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <locale>
#include <sstream>

namespace fs = std::filesystem;

namespace {

constexpr int kMaxIncludeDepth = 64;
constexpr size_t kMaxValues = 50'000'000;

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

bool iequals(const std::string& left, const std::string& right) {
    if (left.size() != right.size()) return false;
    for (size_t i = 0; i < left.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(left[i]);
        const unsigned char b = static_cast<unsigned char>(right[i]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

std::string extract_quoted(const std::string& text) {
    const size_t begin = text.find_first_of("'\"");
    if (begin == std::string::npos) return {};
    const char quote = text[begin];
    const size_t end = text.find(quote, begin + 1);
    if (end == std::string::npos) return {};
    return text.substr(begin + 1, end - begin - 1);
}

// ECLIPSE использует Fortran-экспоненту: 1.5D+2 == 1.5E+2.
std::string normalize_exponent(std::string token) {
    std::replace(token.begin(), token.end(), 'D', 'E');
    std::replace(token.begin(), token.end(), 'd', 'e');
    return token;
}

bool parse_float(const std::string& text, float& out) {
    if (text.empty()) return false;

    // GRDECL всегда использует десятичную точку. Qt переводит LC_NUMERIC
    // в системную локаль (например, ru_RU, где разделитель — запятая),
    // поэтому strtof/stof здесь ненадёжны. Классический потоковый locale
    // гарантирует одинаковый результат в GUI, CLI и Petrel-плагине.
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());

    float value = 0.0f;
    if (!(stream >> value)) return false;
    stream >> std::ws;
    if (!stream.eof()) return false;
    if (!std::isfinite(value)) return false;

    out = value;
    return true;
}

std::string path_key(const fs::path& path) {
    std::error_code ec;
    const fs::path absolute = fs::absolute(path, ec);
    if (ec) return path.string();
    return absolute.lexically_normal().string();
}

} // namespace

Parser::Parser(const std::string& path) : file_path(path) {}

bool Parser::load() {
    file_content.clear();
    std::set<std::string> visited;
    return read_file_and_resolve_includes(file_path, file_content, visited, 0);
}

bool Parser::read_file_and_resolve_includes(const std::string& current_path,
                                            std::string& out_content,
                                            std::set<std::string>& visited,
                                            int depth) {
    if (depth > kMaxIncludeDepth) {
        std::cerr << "Error: INCLUDE nesting too deep at " << current_path << '\n';
        return false;
    }

    const fs::path path(current_path);
    const std::string key = path_key(path);

    if (visited.count(key) != 0) {
        std::cerr << "Warning: skipping cyclic INCLUDE: " << current_path << '\n';
        return true;
    }
    visited.insert(key);

    std::ifstream file(current_path, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file " << current_path << '\n';
        visited.erase(key);
        return false;
    }

    const fs::path current_dir = path.parent_path();
    std::string line;
    while (std::getline(file, line)) {
        strip_comment(line);
        std::string content = trim(line);

        if (content.empty()) continue;

        std::istringstream tokens(content);
        std::string first;
        tokens >> first;

        if (iequals(first, "INCLUDE")) {
            std::string filename = extract_quoted(content);
            if (filename.empty()) {
                // Имя файла может быть на следующей строке.
                if (std::getline(file, line)) {
                    strip_comment(line);
                    filename = extract_quoted(line);
                }
            }
            if (filename.empty()) {
                std::cerr << "Warning: malformed INCLUDE in " << current_path << '\n';
                continue;
            }

            const fs::path include_path = current_dir / fs::path(filename);
            if (!read_file_and_resolve_includes(include_path.string(), out_content,
                                                visited, depth + 1)) {
                std::cerr << "Warning: Failed to include file: " << include_path << '\n';
            }
            continue;
        }

        out_content += line + "\n";
    }

    visited.erase(key);
    return true;
}

std::vector<std::string> Parser::keyword_tokens(const std::string& keyword) const {
    std::vector<std::string> result;
    std::istringstream lines(file_content);
    std::string line;
    bool in_section = false;

    while (std::getline(lines, line)) {
        std::istringstream stream(line);
        std::string token;

        if (!in_section) {
            if (!(stream >> token)) continue;
            if (!iequals(token, keyword)) continue;
            in_section = true;
        }

        while (stream >> token) {
            if (token == "/") {
                in_section = false;
                break;
            }
            if (token.rfind("--", 0) == 0) break;
            result.push_back(token);
        }
    }
    return result;
}

std::vector<int> Parser::get_specgrid() const {
    std::vector<int> dims;
    for (const std::string& token : keyword_tokens("SPECGRID")) {
        if (dims.size() == 3) break;
        try {
            dims.push_back(std::stoi(normalize_exponent(token)));
        } catch (...) {
            // SPECGRID может содержать дополнительные нечисловые поля.
        }
    }
    return dims;
}

std::vector<float> Parser::parse_keyword(const std::string& keyword) const {
    std::vector<float> data;
    float previous = 0.0f;
    bool have_previous = false;

    for (const std::string& raw : keyword_tokens(keyword)) {
        const std::string token = normalize_exponent(raw);
        const size_t star = token.find('*');

        if (star == std::string::npos) {
            float value = 0.0f;
            if (!parse_float(token, value)) continue;
            if (data.size() >= kMaxValues) break;
            data.push_back(value);
            previous = value;
            have_previous = true;
            continue;
        }

        int count = 0;
        try {
            count = std::stoi(token.substr(0, star));
        } catch (...) {
            continue;
        }
        if (count <= 0) continue;

        std::string value_token = token.substr(star + 1);
        float value = previous;
        if (!value_token.empty()) {
            if (!parse_float(value_token, value)) continue;
        } else if (!have_previous) {
            continue;
        }

        if (count > static_cast<int>(kMaxValues - data.size())) {
            std::cerr << "Warning: RLE limit reached in " << keyword << '\n';
            break;
        }
        data.insert(data.end(), static_cast<size_t>(count), value);
        previous = value;
        have_previous = true;
    }

    return data;
}
