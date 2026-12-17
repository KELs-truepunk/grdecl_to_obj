using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace GrdeclPlugin
{
    /// <summary>
    /// P/Invoke в grdecl_core.dll (x64). CallingConvention.Cdecl соответствует
    /// extern "C" по умолчанию в MSVC.
    /// </summary>
    internal static class NativeCore
    {
        private const string DllName = "grdecl_core.dll";

        [DllImport("kernel32", SetLastError = true, CharSet = CharSet.Unicode)]
        private static extern IntPtr LoadLibrary(string fileName);

        /// <summary>
        /// Явно загружаем нативную DLL из каталога сборки: в Petrel рабочий каталог
        /// другой, и стандартный поиск может не найти grdecl_core.dll рядом с плагином.
        /// </summary>
        static NativeCore()
        {
            try
            {
                string dir = Path.GetDirectoryName(typeof(NativeCore).Assembly.Location);
                if (string.IsNullOrEmpty(dir)) return;
                string dll = Path.Combine(dir, DllName);
                if (File.Exists(dll))
                {
                    IntPtr handle = LoadLibrary(dll);
                    PluginLog.Write(handle == IntPtr.Zero
                        ? "NativeCore: не удалось загрузить " + dll
                        : "NativeCore: загружено " + dll);
                }
                else
                {
                    PluginLog.Write("NativeCore: файл не найден " + dll);
                }
            }
            catch (Exception ex)
            {
                PluginLog.Write("NativeCore: исключение при загрузке", ex);
            }
        }

        // Возвращает 0 для отмены. Вызывается из рабочего потока ядра.
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        public delegate int ProgressCallback(
            double progress,
            [MarshalAs(UnmanagedType.LPStr)] string stage,
            IntPtr userData);

        [StructLayout(LayoutKind.Sequential)]
        public struct PrintOptions
        {
            public int code;
            public double size_mm;
            public double pitch_mm;
            public double vertical_scale;
            public int largest_body_only;
            public double layer_pitch_mm; // 0 — использовать pitch_mm
            public IntPtr progress;       // указатель на ProgressCallback
            public IntPtr user_data;
            public int all_cells;         // 1 — все активные ячейки, код игнорируется
        }

        /// <summary>
        /// Отмена, пришедшая из grdecl_core через callback прогресса.
        /// </summary>
        public sealed class BuildCancelledException : OperationCanceledException { }

        [StructLayout(LayoutKind.Sequential)]
        public struct Mesh
        {
            public IntPtr vertices;   // 9 double на треугольник
            public int triangle_count;
        }

        [StructLayout(LayoutKind.Sequential)]
        public struct CodeInfo
        {
            public int code;
            public int total_cells;
            public int active_cells;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
        public struct Stats
        {
            public int triangle_count;
            public double min_x, min_y, min_z;
            public double max_x, max_y, max_z;
            public double size_x, size_y, size_z;
            public int can_undo;
            public int can_redo;
            // Поля добавлены в конец, чтобы совпадать с GrdeclStatsC.
            public int code;
            public int selected_cells;
            public int bodies;
            public double volume;
            public int watertight;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
            public string property_keyword;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
        public struct GridMesh
        {
            public IntPtr vertices;      // 24 float на ячейку
            public int cell_count;
            public IntPtr scalars;
            public int scalar_count;
            public IntPtr cell_indices;
            public int index_count;
        }

        [StructLayout(LayoutKind.Sequential)]
        public struct GridStats
        {
            public int dim_x, dim_y, dim_z;
            public int total_cells;
            public int active_cells;
            public int can_undo;
            public int can_redo;
            public double min_x, min_y, min_z;
            public double max_x, max_y, max_z;
        }

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        public static extern int grdecl_find_property_file(
            string deckPath, string keyword, StringBuilder output, int outputSize);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        public static extern int grdecl_build_print_mesh(
            string deckPath, string propertyPath, string keyword,
            ref PrintOptions options, out Mesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        public static extern void grdecl_free_mesh(ref Mesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        public static extern int grdecl_write_stl(string path, ref Mesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        public static extern int grdecl_write_obj(string path, ref Mesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        public static extern int grdecl_write_ply(string path, ref Mesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_list_property_keywords(
            string propertyPath, StringBuilder output, int outputSize);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_list_property_codes(
            string deckPath, string propertyPath, string keyword,
            [Out] CodeInfo[] output, int maxCount);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_list_property_codes(
            string deckPath, string propertyPath, string keyword,
            IntPtr output, int maxCount);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern IntPtr grdecl_model_create();

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern void grdecl_model_destroy(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_model_load_print(
            IntPtr model, string deckPath, string propertyPath, string keyword,
            ref PrintOptions options);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_model_mesh(IntPtr model, out Mesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_model_edit(
            IntPtr model, int op, double a, double b, double c, double d);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_model_undo(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_model_redo(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_model_reset(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_model_stats(IntPtr model, out Stats stats);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_model_export(
            IntPtr model, string path, int format);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        public static extern IntPtr grdecl_last_error();

        public static string LastError()
        {
            IntPtr ptr = grdecl_last_error();
            return ptr == IntPtr.Zero ? string.Empty : Marshal.PtrToStringAnsi(ptr);
        }

        public static string FindPropertyFile(string deck, string keyword)
        {
            var buffer = new StringBuilder(1024);
            return grdecl_find_property_file(deck, keyword, buffer, buffer.Capacity) == 1
                ? buffer.ToString()
                : string.Empty;
        }

        // Значения должны совпадать с enum в grdecl_c_api.hpp.
        public const int EditTranslate = 0;
        public const int EditRotate = 1;
        public const int EditScale = 2;
        public const int EditPlaceOnTable = 3;
        public const int EditCenterXy = 4;
        public const int EditClip = 5;
        public const int EditKeepLargest = 6;
        public const int EditRemoveSmall = 7;
        public const int EditSmooth = 8;

        public const int FormatStl = 0;
        public const int FormatObj = 1;
        public const int FormatPly = 2;
        public const int FormatGridObj = 3;
        public const int FormatGridPly = 4;
        public const int FormatVtk = 5;
        public const int FormatVtu = 6;

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern IntPtr grdecl_grid_model_create();

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern void grdecl_grid_model_destroy(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_grid_model_load(
            IntPtr model, string deckPath, string propertyPath, string keyword,
            double zScale, int filterReservoir);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_grid_model_mesh(IntPtr model, out GridMesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern void grdecl_free_grid_mesh(ref GridMesh mesh);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_grid_model_edit(
            IntPtr model, int op, double a, double b, double c, double d);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_grid_model_undo(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_grid_model_redo(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_grid_model_reset(IntPtr model);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        private static extern int grdecl_grid_model_stats(IntPtr model, out GridStats stats);

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int grdecl_grid_model_export(IntPtr model, string path, int format);

        public static IntPtr CreateGridModel()
        {
            IntPtr model = grdecl_grid_model_create();
            if (model == IntPtr.Zero)
                throw new InvalidOperationException("не удалось создать сетку: " + LastError());
            return model;
        }

        public static void DestroyGridModel(IntPtr model)
        {
            if (model != IntPtr.Zero) grdecl_grid_model_destroy(model);
        }

        public static void LoadGrid(IntPtr model, string deck, string property,
                                    string keyword, double zScale, bool reservoirOnly)
        {
            if (string.IsNullOrEmpty(property)) property = string.Empty;
            if (string.IsNullOrEmpty(keyword)) keyword = string.Empty;
            if (grdecl_grid_model_load(model, deck, property, keyword,
                                       zScale, reservoirOnly ? 1 : 0) != 1)
                throw new InvalidOperationException("сетка: " + LastError());
        }

        public static float[] GridVertices(IntPtr model, out int cells)
        {
            GridMesh mesh;
            if (grdecl_grid_model_mesh(model, out mesh) != 1)
                throw new InvalidOperationException("сетка: " + LastError());
            try
            {
                cells = mesh.cell_count;
                if (mesh.vertices == IntPtr.Zero || cells <= 0) return new float[0];
                var result = new float[cells * 24];
                Marshal.Copy(mesh.vertices, result, 0, result.Length);
                return result;
            }
            finally
            {
                grdecl_free_grid_mesh(ref mesh);
            }
        }

        public static float[] GridScalars(IntPtr model, out int count)
        {
            GridMesh mesh;
            if (grdecl_grid_model_mesh(model, out mesh) != 1)
                throw new InvalidOperationException("сетка: " + LastError());
            try
            {
                count = mesh.scalar_count;
                if (mesh.scalars == IntPtr.Zero || count <= 0) return new float[0];
                var result = new float[count];
                Marshal.Copy(mesh.scalars, result, 0, result.Length);
                return result;
            }
            finally
            {
                grdecl_free_grid_mesh(ref mesh);
            }
        }

        public static GridStats GridModelStats(IntPtr model)
        {
            GridStats stats;
            if (grdecl_grid_model_stats(model, out stats) != 1)
                throw new InvalidOperationException("статистика сетки: " + LastError());
            return stats;
        }

        public static bool GridEdit(IntPtr model, int op, double a, double b,
                                    double c, double d)
        {
            return grdecl_grid_model_edit(model, op, a, b, c, d) == 1;
        }

        public static bool GridUndo(IntPtr model) => grdecl_grid_model_undo(model) == 1;
        public static bool GridRedo(IntPtr model) => grdecl_grid_model_redo(model) == 1;
        public static bool GridReset(IntPtr model) => grdecl_grid_model_reset(model) == 1;

        public static void ExportGrid(IntPtr model, string path, int format)
        {
            if (grdecl_grid_model_export(model, path, format) != 1)
                throw new InvalidOperationException("экспорт сетки: " + LastError());
        }

        public static string[] ListKeywords(string propertyPath)
        {
            if (string.IsNullOrEmpty(propertyPath)) return new string[0];
            var buffer = new StringBuilder(512);
            if (grdecl_list_property_keywords(propertyPath, buffer, buffer.Capacity) != 1)
                return new string[0];
            return buffer.ToString().Split(new[] { ';' },
                StringSplitOptions.RemoveEmptyEntries);
        }

        public static CodeInfo[] ListCodes(string deck, string property, string keyword)
        {
            int count = grdecl_list_property_codes(deck, property, keyword,
                                                   IntPtr.Zero, 0);
            if (count <= 0) return new CodeInfo[0];
            var codes = new CodeInfo[count];
            int filled = grdecl_list_property_codes(deck, property, keyword,
                                                    codes, count);
            if (filled <= 0) return new CodeInfo[0];
            if (filled < count) Array.Resize(ref codes, filled);
            return codes;
        }

        public static IntPtr CreateModel()
        {
            IntPtr model = grdecl_model_create();
            if (model == IntPtr.Zero)
                throw new InvalidOperationException("не удалось создать модель: " + LastError());
            return model;
        }

        public static void DestroyModel(IntPtr model)
        {
            if (model != IntPtr.Zero) grdecl_model_destroy(model);
        }

        /// <summary>
        /// Строит печатный меш в модели. После успеха состояние читается через
        /// ModelMesh/ModelStats; повторный вызов заменяет модель и очищает undo.
        /// </summary>
        public static void LoadModel(IntPtr model, string deck, string property,
                                     string keyword, PrintOptions options,
                                     ProgressCallback progress = null)
        {
            if (progress != null)
            {
                options.progress = Marshal.GetFunctionPointerForDelegate(progress);
                options.user_data = IntPtr.Zero;
            }
            int status;
            try
            {
                status = grdecl_model_load_print(model, deck, property, keyword,
                                                 ref options);
            }
            finally
            {
                GC.KeepAlive(progress);
            }
            if (status != 1)
            {
                string error = LastError();
                throw error == "cancelled"
                    ? (Exception)new BuildCancelledException()
                    : new InvalidOperationException(error);
            }
        }

        public static double[] ModelMesh(IntPtr model, out int triangles)
        {
            Mesh mesh;
            if (grdecl_model_mesh(model, out mesh) != 1)
            {
                triangles = 0;
                throw new InvalidOperationException(LastError());
            }
            try
            {
                triangles = mesh.triangle_count;
                int count = checked(triangles * 9);
                var result = new double[count];
                Marshal.Copy(mesh.vertices, result, 0, count);
                return result;
            }
            finally
            {
                grdecl_free_mesh(ref mesh);
            }
        }

        public static Stats ModelStats(IntPtr model)
        {
            Stats stats;
            if (grdecl_model_stats(model, out stats) != 1)
                throw new InvalidOperationException(LastError());
            return stats;
        }

        public static bool Edit(IntPtr model, int op, double a, double b,
                                double c, double d)
        {
            return grdecl_model_edit(model, op, a, b, c, d) == 1;
        }

        public static bool Undo(IntPtr model) => grdecl_model_undo(model) == 1;

        public static bool Redo(IntPtr model) => grdecl_model_redo(model) == 1;

        public static bool Reset(IntPtr model) => grdecl_model_reset(model) == 1;

        public static void ExportModel(IntPtr model, string path, int format)
        {
            if (grdecl_model_export(model, path, format) != 1)
                throw new InvalidOperationException(LastError());
        }

        /// <summary>
        /// Копирует меш в управляемую память и сразу освобождает буфер ядра.
        /// </summary>
        public static double[] BuildMesh(string deck, string property, string keyword,
                                         PrintOptions options, out int triangles,
                                         ProgressCallback progress = null)
        {
            if (progress != null)
            {
                options.progress = Marshal.GetFunctionPointerForDelegate(progress);
                options.user_data = IntPtr.Zero;
            }
            Mesh mesh;
            int status;
            try
            {
                status = grdecl_build_print_mesh(deck, property, keyword,
                                                 ref options, out mesh);
            }
            finally
            {
                // Делегат должен жить, пока ядро держит указатель на него.
                GC.KeepAlive(progress);
            }
            if (status != 1)
            {
                triangles = 0;
                string error = LastError();
                throw error == "cancelled"
                    ? (Exception)new BuildCancelledException()
                    : new InvalidOperationException(error);
            }
            try
            {
                triangles = mesh.triangle_count;
                int count = checked(triangles * 9);
                var result = new double[count];
                Marshal.Copy(mesh.vertices, result, 0, count);
                return result;
            }
            finally
            {
                grdecl_free_mesh(ref mesh);
            }
        }

        public static void WriteStl(string path, double[] vertices) =>
            WriteMesh(grdecl_write_stl, "STL", path, vertices);

        public static void WriteObj(string path, double[] vertices) =>
            WriteMesh(grdecl_write_obj, "OBJ", path, vertices);

        public static void WritePly(string path, double[] vertices) =>
            WriteMesh(grdecl_write_ply, "PLY", path, vertices);

        private delegate int WriteMeshFn(string path, ref Mesh mesh);

        private static void WriteMesh(WriteMeshFn writer, string format,
                                      string path, double[] vertices)
        {
            IntPtr buffer = Marshal.AllocHGlobal(checked(vertices.Length * sizeof(double)));
            try
            {
                Marshal.Copy(vertices, 0, buffer, vertices.Length);
                var mesh = new Mesh { vertices = buffer, triangle_count = vertices.Length / 9 };
                if (writer(path, ref mesh) != 1)
                    throw new InvalidOperationException(
                        format + ": " + LastError());
            }
            finally
            {
                Marshal.FreeHGlobal(buffer);
            }
        }
    }
}
