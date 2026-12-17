#pragma once

// Плоский C API для P/Invoke из Ocean-плагина Petrel.
// Никаких Qt/VTK и STL-типов в сигнатурах: только указатели и счётчики.

#if defined(_WIN32) && defined(GRDECL_CORE_SHARED)
    #define GRDECL_API __declspec(dllexport)
#else
    #define GRDECL_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Возвращает 0, если операцию нужно отменить. Вызывается из рабочего потока.
typedef int (*GrdeclProgressCallback)(double progress, const char* stage,
                                      void* user_data);

struct GrdeclPrintOptionsC {
    int code;                 // код свойства, по умолчанию 5
    double size_mm;           // самая длинная сторона модели, мм
    double pitch_mm;          // шаг по X/Y, мм
    double vertical_scale;    // масштаб по Z
    int largest_body_only;    // оставить только самое большое тело
    // Поля ниже добавлены в конец, чтобы не ломать старые вызывающие.
    double layer_pitch_mm;    // 0 — использовать pitch_mm
    GrdeclProgressCallback progress;
    void* user_data;
    // Печатать все активные ячейки (ACTNUM), игнорируя code и свойство.
    // В этом режиме property_path/keyword могут быть nullptr или "".
    int all_cells;
};

struct GrdeclMeshC {
    double* vertices;         // 9 double на треугольник
    int triangle_count;
};

struct GrdeclCodeInfoC {
    int code;                 // значение свойства
    int total_cells;          // всего ячеек с этим кодом в файле
    int active_cells;         // из них активных по ACTNUM
};

struct GrdeclStatsC {
    int triangle_count;
    double min_x, min_y, min_z;  // габариты, мм
    double max_x, max_y, max_z;
    double size_x, size_y, size_z;
    int can_undo;
    int can_redo;
    // Поля ниже добавлены в конец, чтобы не ломать старые вызывающие.
    // Повторяют статистику, которую показывает Qt-просмотрщик.
    int code;                 // код свойства, использованный при сборке
    int selected_cells;       // активных ячеек с этим кодом
    int bodies;               // связных тел в исходной модели
    double volume;            // объём текущего меша, мм³
    int watertight;           // 1 — замкнутая поверхность с верной ориентацией
    char property_keyword[64];// FLUIDS / SAT_ZONES / SATNUM / PORO
};

// Операции редактора для grdecl_model_edit.
enum {
    GRDECL_EDIT_TRANSLATE = 0,     // a, b, c — dx, dy, dz
    GRDECL_EDIT_ROTATE = 1,        // a — ось (0=X, 1=Y, 2=Z), b — угол, градусы
    GRDECL_EDIT_SCALE = 2,         // a, b, c — sx, sy, sz
    GRDECL_EDIT_PLACE_ON_TABLE = 3,// минимальный Z становится нулём
    GRDECL_EDIT_CENTER_XY = 4,
    GRDECL_EDIT_CLIP = 5,          // a, b, c — нормаль, d — отступ
    GRDECL_EDIT_KEEP_LARGEST = 6,
    GRDECL_EDIT_REMOVE_SMALL = 7,   // a — минимальный размер тела
    // a — итерации Taubin, b — сила; только печатный меш, как в Qt.
    GRDECL_EDIT_SMOOTH = 8
};

// Форматы grdecl_model_export (печатный меш).
enum {
    GRDECL_FORMAT_STL = 0,
    GRDECL_FORMAT_OBJ = 1,
    GRDECL_FORMAT_PLY = 2
};

// Дополнительные форматы для grdecl_grid_model_export (обычная сетка).
// Значения продолжают общий список, чтобы не ломать старые вызовы.
enum {
    GRDECL_FORMAT_GRID_OBJ = 3,
    GRDECL_FORMAT_GRID_PLY = 4,
    GRDECL_FORMAT_VTK = 5,
    GRDECL_FORMAT_VTU = 6
};

// Возвращает 1, если файл найден, 0 в противном случае.
GRDECL_API int grdecl_find_property_file(const char* deck_path,
                                         const char* keyword,
                                         char* output,
                                         int output_size);

// Возвращает 1 при успехе. Память mesh нужно освободить через grdecl_free_mesh.
GRDECL_API int grdecl_build_print_mesh(const char* deck_path,
                                       const char* property_path,
                                       const char* keyword,
                                       const GrdeclPrintOptionsC* options,
                                       GrdeclMeshC* mesh);

GRDECL_API void grdecl_free_mesh(GrdeclMeshC* mesh);

GRDECL_API int grdecl_write_stl(const char* path, const GrdeclMeshC* mesh);
GRDECL_API int grdecl_write_obj(const char* path, const GrdeclMeshC* mesh);
GRDECL_API int grdecl_write_ply(const char* path, const GrdeclMeshC* mesh);

// Ключевые слова, найденные в файле свойства, через ';' (например "FLUIDS;PORO").
// Возвращает 1 при успехе, 0 если файл не прочитан.
GRDECL_API int grdecl_list_property_keywords(const char* property_path,
                                             char* output,
                                             int output_size);

// Коды свойства, отсортированные по возрастанию. Если output == nullptr или
// max_count == 0, возвращает только количество. Иначе заполняет не более
// max_count записей и возвращает полное количество кодов.
GRDECL_API int grdecl_list_property_codes(const char* deck_path,
                                          const char* property_path,
                                          const char* keyword,
                                          GrdeclCodeInfoC* output,
                                          int max_count);

// Модель с состоянием: загрузка печатного меша, правки, статистика, экспорт.
// Указатель непрозрачный; освобождать через grdecl_model_destroy.
typedef struct GrdeclModelC GrdeclModelC;

GRDECL_API GrdeclModelC* grdecl_model_create(void);
GRDECL_API void grdecl_model_destroy(GrdeclModelC* model);

// Строит печатный меш и заменяет состояние модели (сбрасывает undo/redo).
GRDECL_API int grdecl_model_load_print(GrdeclModelC* model,
                                       const char* deck_path,
                                       const char* property_path,
                                       const char* keyword,
                                       const GrdeclPrintOptionsC* options);

// Копия текущего меша. Освобождать через grdecl_free_mesh.
GRDECL_API int grdecl_model_mesh(const GrdeclModelC* model, GrdeclMeshC* mesh);

// Применяет операцию редактора. Возвращает 1 при успехе. Независимо от
// результата (кроме неверного handle) состояние можно прочитать заново.
GRDECL_API int grdecl_model_edit(GrdeclModelC* model, int op,
                                 double a, double b, double c, double d);

GRDECL_API int grdecl_model_undo(GrdeclModelC* model);
GRDECL_API int grdecl_model_redo(GrdeclModelC* model);
GRDECL_API int grdecl_model_reset(GrdeclModelC* model);

GRDECL_API int grdecl_model_stats(const GrdeclModelC* model,
                                  GrdeclStatsC* stats);

// Пишет текущий меш в STL/OBJ/PLY (GRDECL_FORMAT_*).
GRDECL_API int grdecl_model_export(const GrdeclModelC* model,
                                   const char* path, int format);

// Текст последней ошибки для логирования в Petrel.
GRDECL_API const char* grdecl_last_error();

// ---------------------------------------------------------------------------
// Обычная corner-point сетка (режим «Данные» Qt-просмотрщика).
// Позволяет плагину показывать и редактировать сетку, а не только печатный меш.
// ---------------------------------------------------------------------------

struct GrdeclGridMeshC {
    float* vertices;      // 24 float (8 точек) на ячейку
    int cell_count;
    float* scalars;       // по одному значению свойства на ячейку
    int scalar_count;
    int* cell_indices;    // номер ячейки полной сетки для каждого блока
    int index_count;
};

struct GrdeclGridStatsC {
    int dim_x, dim_y, dim_z;
    int total_cells;
    int active_cells;
    int can_undo;
    int can_redo;
    double min_x, min_y, min_z;
    double max_x, max_y, max_z;
};

typedef struct GrdeclGridModelC GrdeclGridModelC;

GRDECL_API GrdeclGridModelC* grdecl_grid_model_create(void);
GRDECL_API void grdecl_grid_model_destroy(GrdeclGridModelC* model);

// filter_reservoir=1 оставляет только ячейки со свойством == 5 (FLUIDS).
// z_scale — множитель глубины, как поле Z-Scale в Qt.
GRDECL_API int grdecl_grid_model_load(GrdeclGridModelC* model,
                                      const char* deck_path,
                                      const char* property_path,
                                      const char* keyword,
                                      double z_scale,
                                      int filter_reservoir);

GRDECL_API void grdecl_free_grid_mesh(GrdeclGridMeshC* mesh);
GRDECL_API int grdecl_grid_model_mesh(const GrdeclGridModelC* model,
                                      GrdeclGridMeshC* mesh);

// Те же операции редактора, что и для печатного меша. SCALE/CLIP и т.д.
// работают с GridState; SMOOTH неприменим и вернёт 0.
GRDECL_API int grdecl_grid_model_edit(GrdeclGridModelC* model, int op,
                                      double a, double b, double c, double d);
GRDECL_API int grdecl_grid_model_undo(GrdeclGridModelC* model);
GRDECL_API int grdecl_grid_model_redo(GrdeclGridModelC* model);
GRDECL_API int grdecl_grid_model_reset(GrdeclGridModelC* model);
GRDECL_API int grdecl_grid_model_stats(const GrdeclGridModelC* model,
                                       GrdeclGridStatsC* stats);

// GRDECL_FORMAT_GRID_OBJ/PLY/VTK/VTU и GRDECL_FORMAT_STL (сетка в STL).
GRDECL_API int grdecl_grid_model_export(const GrdeclGridModelC* model,
                                        const char* path, int format);

#ifdef __cplusplus
} // extern "C"
#endif
