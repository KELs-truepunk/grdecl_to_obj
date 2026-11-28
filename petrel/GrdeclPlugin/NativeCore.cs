using System;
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

        [StructLayout(LayoutKind.Sequential)]
        public struct PrintOptions
        {
            public int code;
            public double size_mm;
            public double pitch_mm;
            public double vertical_scale;
            public int largest_body_only;
        }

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
                                         PrintOptions options, out int triangles)
        {
            Mesh mesh;
            if (grdecl_build_print_mesh(deck, property, keyword, ref options, out mesh) != 1)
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

        public static void WriteStl(string path, double[] vertices)
        {
            IntPtr buffer = Marshal.AllocHGlobal(checked(vertices.Length * sizeof(double)));
            try
            {
                Marshal.Copy(vertices, 0, buffer, vertices.Length);
                var mesh = new Mesh { vertices = buffer, triangle_count = vertices.Length / 9 };
                if (grdecl_write_stl(path, ref mesh) != 1)
                    throw new InvalidOperationException(LastError());
            }
            finally
            {
                Marshal.FreeHGlobal(buffer);
            }
        }
    }
}
