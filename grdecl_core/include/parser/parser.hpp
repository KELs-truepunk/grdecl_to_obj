#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <vector>

// Читает GRDECL-файл, раскрывает INCLUDE и RLE (n*value, n*).
// Никаких зависимостей от Qt/VTK.
class Parser {
public:
    explicit Parser(const std::string& file_path);

    bool load();

    // Возвращает {nx, ny, nz} из SPECGRID или пустой вектор.
    std::vector<int> get_specgrid() const;

    // Возвращает числа раздела keyword (в том числе по несколько раз
    // встречающегося в файле), с раскрытием RLE и D-экспоненты.
    std::vector<float> parse_keyword(const std::string& keyword) const;

private:
    std::string file_path;
    std::string file_content;

    bool read_file_and_resolve_includes(const std::string& cur_path,
                                        std::string& out_content,
                                        std::set<std::string>& visited,
                                        int depth);

    std::vector<std::string> keyword_tokens(const std::string& keyword) const;
};
