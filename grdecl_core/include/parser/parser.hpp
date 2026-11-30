#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/progress.hpp"

// Читает GRDECL-файл, раскрывает INCLUDE и RLE (n*value, n*).
// Никаких зависимостей от Qt/VTK.
//
// Файлы не собираются в одну строку: load() запоминает только список
// исходников в порядке раскрытия INCLUDE, а parse_keyword() читает их
// построчно и сразу расширяет RLE в выходной вектор. Это позволяет
// работать с decks размером в гигабайты без vector<string> на сотни
// миллионов чисел.
class Parser {
public:
    explicit Parser(const std::string& file_path);

    bool load();

    // Возвращает {nx, ny, nz} из SPECGRID или пустой вектор.
    std::vector<int> get_specgrid() const;

    // Быстрая проверка наличия keyword без разбора его значений.
    bool has_keyword(const std::string& keyword) const;

    // Необязательный прогресс. expected_values — ожидаемое число чисел в keyword,
    // используется для расчёта fraction; 0 означает «неизвестно».
    // Возврат false из callback прерывает чтение исключением grdecl_core::Cancelled.
    void set_progress(grdecl_core::ProgressCallback callback,
                      size_t expected_values = 0) {
        progress_ = std::move(callback);
        progress_expected_ = expected_values;
    }

    // Возвращает числа раздела keyword (в том числе по несколько раз
    // встречающегося в файле), с раскрытием RLE и D-экспоненты.
    // При превышении разумного лимита бросает std::runtime_error.
    std::vector<float> parse_keyword(const std::string& keyword) const;

    // Один запрос на keyword. expected_values используется только для прогресса.
    struct KeywordRequest {
        std::string keyword;
        size_t expected_values = 0;
        std::vector<float> values; // заполняется результатом разбора
    };

    // Читает несколько keyword за один проход по файлам. Это ключевая
    // оптимизация печатного пайплайна: COORD/ZCORN/ACTNUM/property раньше
    // требовали четырёх полных проходов по одному и тому же deck.
    // Порядок элементов requests сохраняется; уже накопленные values очищаются.
    // progress вызывается со стадией "parse <keyword>" и долей этого keyword.
    bool parse_keywords(std::vector<KeywordRequest>& requests,
                        const grdecl_core::ProgressCallback& progress = {}) const;

private:
    struct SourceRange {
        std::string path;
        size_t begin_line = 1; // включительно, 1-based
        size_t end_line = 1;   // эксклюзивно
    };

    std::string file_path;
    grdecl_core::ProgressCallback progress_;
    size_t progress_expected_ = 0;
    // Фрагменты файлов в порядке потока токенов (INCLUDE уже раскрыты).
    // Диапазоны нужны, потому что один файл может быть до и после INCLUDE.
    std::vector<SourceRange> source_files_;

    bool collect_source_files(const std::string& current_path,
                              std::vector<SourceRange>& out,
                              std::set<std::string>& visited,
                              int depth);
};
