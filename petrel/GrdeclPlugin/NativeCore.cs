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
