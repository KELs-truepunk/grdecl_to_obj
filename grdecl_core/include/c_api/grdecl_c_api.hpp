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
};

struct GrdeclMeshC {
    double* vertices;         // 9 double на треугольник
    int triangle_count;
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

// Текст последней ошибки для логирования в Petrel.
GRDECL_API const char* grdecl_last_error();

#ifdef __cplusplus
} // extern "C"
#endif
