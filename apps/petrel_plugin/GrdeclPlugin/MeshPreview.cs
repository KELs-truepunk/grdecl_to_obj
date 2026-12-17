using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace GrdeclPlugin
{
    /// <summary>
    /// 3D-превью без внешних библиотек: проекция треугольников и программный
    /// Z-буфер. Мышью можно вращать модель, колесом — зумить, двойным щелчком —
    /// вернуть масштаб.
    ///
    /// Ранее здесь для каждого треугольника создавался объект + массив PointF,
    /// всё это сортировалось и рисовалось отдельными GDI+-вызовами. На модели
    /// в 200k треугольников панель «залипала». Теперь проекция и растер
    /// пересчитываются только при изменении камеры/размера, а рисование идёт
    /// одним Bitmap через LockBits.
    /// </summary>
    internal sealed class MeshPreview : Panel
    {
        private const int BackgroundArgb = unchecked((int)0xFF121C2E);

        private double[] vertices;
        private double yaw = -0.7;
        private double pitch = 0.55;
        private double zoom = 1.0;
        private Point? lastMouse;
        private double centerX, centerY, centerZ;
        private double span = 1.0;

        // Кэш камеры: по три вершины на треугольник. rotX/rotY — координаты
        // после поворота (для нормали), viewX/viewY — уже экранные пиксели.
        private float[] rotX;
        private float[] rotY;
        private float[] viewX;
        private float[] viewY;
        private float[] viewZ;

        // Кэш растра: создаётся только при изменении размера контрола.
        private Bitmap bitmap;
        private int[] pixels;
        private float[] depthBuffer;
        private bool dirty = true;
        private bool showAxes = true;

        private float[] gridVertices;
        private float[] gridScalars;
        private int gridCells;
        private double gridCenterX, gridCenterY, gridCenterZ;
        private double gridSpan = 1.0;

        private static readonly int[,] CellEdges = new int[,]
        {
            {0,1},{1,2},{2,3},{3,0},
            {4,5},{5,6},{6,7},{7,4},
            {0,4},{1,5},{2,6},{3,7}
        };

        public bool ShowAxes
        {
            get { return showAxes; }
            set
            {
                if (showAxes == value) return;
                showAxes = value;
                dirty = true;
                Invalidate();
            }
        }

        public MeshPreview()
        {
            DoubleBuffered = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint |
                     ControlStyles.UserPaint |
                     ControlStyles.OptimizedDoubleBuffer, true);
            MouseDown += OnMouseDown;
            MouseMove += OnMouseMove;
            MouseUp += OnMouseUp;
            MouseWheel += OnMouseWheel;
            DoubleClick += (s, e) => { zoom = 1.0; dirty = true; Invalidate(); };
            Resize += (s, e) => { dirty = true; Invalidate(); };
        }

        public void SetMesh(double[] mesh)
        {
            vertices = mesh;
            gridVertices = null;
            gridScalars = null;
            gridCells = 0;
            RecomputeBounds();
            zoom = 1.0;
            dirty = true;
            Invalidate();
        }

        /// <summary>
        /// Обычная сетка: восемь точек (24 float) на ячейку и скалярproperty.
        /// Для больших моделей рисуется равномерно прореженный каркас,
        /// иначе программный рендер в dockable-панели будет тормозить.
        /// </summary>
        public void SetGrid(float[] cellVertices, float[] cellScalars, int cellCount)
        {
            vertices = null;
            gridVertices = cellVertices;
            gridScalars = cellScalars;
            gridCells = cellCount;
            RecomputeGridBounds();
            zoom = 1.0;
            dirty = true;
            Invalidate();
        }

        private void RecomputeGridBounds()
        {
            if (gridVertices == null || gridVertices.Length < 24)
            {
                gridCenterX = gridCenterY = gridCenterZ = 0.0;
                gridSpan = 1.0;
                return;
            }
            float minX = float.MaxValue, minY = float.MaxValue, minZ = float.MaxValue;
            float maxX = float.MinValue, maxY = float.MinValue, maxZ = float.MinValue;
            for (int i = 0; i < gridVertices.Length; i += 3)
            {
                minX = Math.Min(minX, gridVertices[i]);
                minY = Math.Min(minY, gridVertices[i + 1]);
                minZ = Math.Min(minZ, gridVertices[i + 2]);
                maxX = Math.Max(maxX, gridVertices[i]);
                maxY = Math.Max(maxY, gridVertices[i + 1]);
                maxZ = Math.Max(maxZ, gridVertices[i + 2]);
            }
            gridCenterX = (minX + maxX) / 2.0;
            gridCenterY = (minY + maxY) / 2.0;
            gridCenterZ = (minZ + maxZ) / 2.0;
            gridSpan = Math.Max(maxX - minX, Math.Max(maxY - minY, maxZ - minZ));
            if (gridSpan < 1e-9) gridSpan = 1.0;
        }

        private void RecomputeBounds()
        {
            if (vertices == null || vertices.Length < 9)
            {
                centerX = centerY = centerZ = 0.0;
                span = 1.0;
                return;
            }
            double minX = double.MaxValue, minY = double.MaxValue, minZ = double.MaxValue;
            double maxX = double.MinValue, maxY = double.MinValue, maxZ = double.MinValue;
            for (int i = 0; i < vertices.Length; i += 3)
            {
                minX = Math.Min(minX, vertices[i]);
                minY = Math.Min(minY, vertices[i + 1]);
                minZ = Math.Min(minZ, vertices[i + 2]);
                maxX = Math.Max(maxX, vertices[i]);
                maxY = Math.Max(maxY, vertices[i + 1]);
                maxZ = Math.Max(maxZ, vertices[i + 2]);
            }
            centerX = (minX + maxX) / 2.0;
            centerY = (minY + maxY) / 2.0;
            centerZ = (minZ + maxZ) / 2.0;
            span = Math.Max(maxX - minX, Math.Max(maxY - minY, maxZ - minZ));
            if (span < 1e-9) span = 1.0;
        }

        /// <summary>
        /// Масштаб считается от текущего размера контрола при каждой перестройке
        /// камеры: при стыковке панель меняет размер уже после SetMesh.
        /// </summary>
        private double FitScale()
        {
            return Math.Min(Width, Height) * 0.92 / span * zoom;
        }

        private bool EnsureBuffer()
        {
            if (Width <= 0 || Height <= 0) return false;
            if (bitmap != null && bitmap.Width == Width && bitmap.Height == Height)
                return true;

            if (bitmap != null) bitmap.Dispose();
            bitmap = new Bitmap(Width, Height, PixelFormat.Format32bppArgb);
            pixels = new int[Width * Height];
            depthBuffer = new float[Width * Height];
            dirty = true;
            return true;
        }

        private void RebuildRaster()
        {
            if (!EnsureBuffer()) return;

            for (int i = 0; i < pixels.Length; ++i)
            {
                pixels[i] = BackgroundArgb;
                depthBuffer[i] = float.MaxValue;
            }

            if (vertices != null && vertices.Length >= 9)
            {
                DrawTriangleMesh();
            }
            else if (gridVertices != null && gridVertices.Length >= 24)
            {
                DrawGridMesh();
            }
            FlushBitmap();
        }

        private void DrawTriangleMesh()
        {
            int pointCount = vertices.Length / 3;
            if (viewX == null || viewX.Length < pointCount)
            {
                rotX = new float[pointCount];
                rotY = new float[pointCount];
                viewX = new float[pointCount];
                viewY = new float[pointCount];
                viewZ = new float[pointCount];
            }

            double cosY = Math.Cos(yaw), sinY = Math.Sin(yaw);
            double cosP = Math.Cos(pitch), sinP = Math.Sin(pitch);
            double scale = FitScale();
            double halfW = Width / 2.0;
            double halfH = Height / 2.0;

            // Поворот вокруг Z (yaw), затем наклон (pitch). Камера смотрит
            // вдоль -viewZ: чем больше viewZ, тем ближе точка.
            for (int v = 0; v < pointCount; ++v)
            {
                int offset = v * 3;
                double x = vertices[offset] - centerX;
                double y = vertices[offset + 1] - centerY;
                double z = vertices[offset + 2] - centerZ;

                double rx = x * cosY - y * sinY;
                double ry = x * sinY + y * cosY;
                double py = ry * cosP - z * sinP;
                double pz = ry * sinP + z * cosP;

                rotX[v] = (float)rx;
                rotY[v] = (float)py;
                viewZ[v] = (float)pz;
                viewX[v] = (float)(halfW + rx * scale);
                viewY[v] = (float)(halfH - py * scale);
            }

            DrawTriangles(pointCount / 3);
        }

        private void DrawGridMesh()
        {
            if (Width <= 0 || Height <= 0) return;
            int points = gridVertices.Length / 3;
            if (viewX == null || viewX.Length < points)
            {
                rotX = new float[points];
                rotY = new float[points];
                viewX = new float[points];
                viewY = new float[points];
                viewZ = new float[points];
            }

            double cosY = Math.Cos(yaw), sinY = Math.Sin(yaw);
            double cosP = Math.Cos(pitch), sinP = Math.Sin(pitch);
            double scale = Math.Min(Width, Height) * 0.92 / gridSpan * zoom;
            double halfW = Width / 2.0;
            double halfH = Height / 2.0;
            for (int v = 0; v < points; ++v)
            {
                int offset = v * 3;
                double x = gridVertices[offset] - gridCenterX;
                double y = gridVertices[offset + 1] - gridCenterY;
                double z = gridVertices[offset + 2] - gridCenterZ;
                double rx = x * cosY - y * sinY;
                double ry = x * sinY + y * cosY;
                double py = ry * cosP - z * sinP;
                double pz = ry * sinP + z * cosP;
                rotX[v] = (float)rx;
                rotY[v] = (float)py;
                viewZ[v] = (float)pz;
                viewX[v] = (float)(halfW + rx * scale);
                viewY[v] = (float)(halfH - py * scale);
            }

            // Каркас большого месторождения прореживаем: иначе GDI+ на каждый
            // кадр камеры рисует миллионы линий.
            int stride = Math.Max(1, gridCells / 6000);
            using (var graphics = Graphics.FromImage(bitmap))
            using (var grayPen = new Pen(Color.FromArgb(180, 150, 160, 175), 1f))
            using (var oilPen = new Pen(Color.FromArgb(230, 220, 140, 60), 1.5f))
            {
                for (int cell = 0; cell < gridCells; ++cell += stride)
                {
                    bool reservoir = gridScalars != null && cell < gridScalars.Length &&
                                     gridScalars[cell] >= 4.5f && gridScalars[cell] <= 5.5f;
                    Pen pen = reservoir ? oilPen : grayPen;
                    int b = cell * 8;
                    for (int e = 0; e < CellEdges.GetLength(0); ++e)
                    {
                        int u = CellEdges[e, 0], v = CellEdges[e, 1];
                        graphics.DrawLine(pen,
                            viewX[b + u], viewY[b + u],
                            viewX[b + v], viewY[b + v]);
                    }
                }
            }
        }

        private void FlushBitmap()
        {
            var rect = new Rectangle(0, 0, bitmap.Width, bitmap.Height);
            var data = bitmap.LockBits(rect, ImageLockMode.WriteOnly,
                                       PixelFormat.Format32bppArgb);
            try
            {
                Marshal.Copy(pixels, 0, data.Scan0, pixels.Length);
            }
            finally
            {
                bitmap.UnlockBits(data);
            }

            if (showAxes) DrawAxes(bitmap);
            dirty = false;
        }

        /// <summary>
        /// Триада XYZ в левом нижнем углу. Направления берутся из той же
        /// камеры, что и у модели, чтобы оси не «отставали» при вращении.
        /// </summary>
        private void DrawAxes(Bitmap target)
        {
            using (var graphics = Graphics.FromImage(target))
            {
                int originX = 34;
                int originY = Height - 34;
                double cosY = Math.Cos(yaw), sinY = Math.Sin(yaw);
                double cosP = Math.Cos(pitch), sinP = Math.Sin(pitch);
                const double length = 28.0;

                DrawAxis(graphics, "X", Color.FromArgb(255, 214, 82, 82),
                    originX, originY,
                    originX + cosY * length,
                    originY - sinY * cosP * length);
                DrawAxis(graphics, "Y", Color.FromArgb(255, 112, 200, 120),
                    originX, originY,
                    originX - sinY * length,
                    originY - cosY * cosP * length);
                DrawAxis(graphics, "Z", Color.FromArgb(255, 96, 150, 235),
                    originX, originY,
                    originX,
                    originY + sinP * length);
            }
        }

        private static void DrawAxis(Graphics graphics, string label, Color color,
                                     int x0, int y0, double x1, double y1)
        {
            using (var pen = new Pen(color, 2f))
            {
                graphics.DrawLine(pen, x0, y0, (float)x1, (float)y1);
            }
            using (var font = new Font("Arial", 8f, FontStyle.Bold))
            using (var brush = new SolidBrush(color))
            {
                graphics.DrawString(label, font, brush, (float)x1 + 2, (float)y1 - 6);
            }
        }

        private void DrawTriangles(int triangles)
        {
            // Нормализованный источник света в координатах камеры.
            const float lx = 0.35f, ly = 0.50f, lz = 0.79f;

            for (int t = 0; t < triangles; ++t)
            {
                int a = t * 3, b = a + 1, c = a + 2;
                float ax = viewX[a], ay = viewY[a];
                float bx = viewX[b], by = viewY[b];
                float cx = viewX[c], cy = viewY[c];

                float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
                if (Math.Abs(area) < 1e-5f) continue;

                int minX = Math.Max(0, (int)Math.Floor(Math.Min(ax, Math.Min(bx, cx))));
                int maxX = Math.Min(Width - 1, (int)Math.Ceiling(Math.Max(ax, Math.Max(bx, cx))));
                int minY = Math.Max(0, (int)Math.Floor(Math.Min(ay, Math.Min(by, cy))));
                int maxY = Math.Min(Height - 1, (int)Math.Ceiling(Math.Max(ay, Math.Max(by, cy))));
                if (minX > maxX || minY > maxY) continue;

                // Плоское освещение по нормали в координатах камеры.
                float ux = rotX[b] - rotX[a], uy = rotY[b] - rotY[a];
                float vx = rotX[c] - rotX[a], vy = rotY[c] - rotY[a];
                float uz = viewZ[b] - viewZ[a];
                float vz = viewZ[c] - viewZ[a];
                float nx = uy * vz - uz * vy;
                float ny = uz * vx - ux * vz;
                float nz = ux * vy - uy * vx;
                float length = (float)Math.Sqrt(nx * nx + ny * ny + nz * nz);
                float shade = length > 1e-6f
                    ? Math.Abs((nx * lx + ny * ly + nz * lz) / length)
                    : 1.0f;
                float k = 0.35f + 0.65f * shade;
                int r = Math.Min(255, (int)(70 + 150 * k));
                int g = Math.Min(255, (int)(45 + 115 * k));
                int blue = Math.Min(255, (int)(20 + 40 * k));
                uint argb = 0xFF000000u | ((uint)r << 16) | ((uint)g << 8) | (uint)blue;
                int color = unchecked((int)argb);

                float inv = 1.0f / area;
                // Камера смотрит вдоль -viewZ: чем больше viewZ, тем ближе
                // точка. Инвертируем, чтобы в Z-буфере выигрывал минимум.
                float depth = -(viewZ[a] + viewZ[b] + viewZ[c]) / 3.0f;
                for (int y = minY; y <= maxY; ++y)
                {
                    float py = y + 0.5f;
                    int row = y * Width;
                    for (int x = minX; x <= maxX; ++x)
                    {
                        float px = x + 0.5f;
                        float wC = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * inv;
                        float wA = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * inv;
                        float wB = 1.0f - wC - wA;
                        if (wA < 0.0f || wB < 0.0f || wC < 0.0f) continue;

                        int index = row + x;
                        if (depth < depthBuffer[index])
                        {
                            depthBuffer[index] = depth;
                            pixels[index] = color;
                        }
                    }
                }
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            if (dirty) RebuildRaster();
            if (bitmap != null)
                e.Graphics.DrawImageUnscaled(bitmap, 0, 0);

            if (vertices == null || vertices.Length < 9)
            {
                using (var font = new Font(FontFamily.GenericSansSerif, 9))
                using (var brush = new SolidBrush(Color.Silver))
                    e.Graphics.DrawString("Нет модели. Нажмите «Построить».", font, brush, 12, 12);
            }
        }

        private void OnMouseDown(object sender, MouseEventArgs e)
        {
            lastMouse = e.Location;
        }

        private void OnMouseMove(object sender, MouseEventArgs e)
        {
            if (!lastMouse.HasValue || e.Button == MouseButtons.None) return;
            yaw += (e.X - lastMouse.Value.X) * 0.01;
            pitch += (e.Y - lastMouse.Value.Y) * 0.01;
            lastMouse = e.Location;
            dirty = true;
            Invalidate();
        }

        private void OnMouseUp(object sender, MouseEventArgs e)
        {
            lastMouse = null;
        }

        private void OnMouseWheel(object sender, MouseEventArgs e)
        {
            if (vertices == null || vertices.Length < 9) return;
            zoom *= e.Delta > 0 ? 1.15 : 1.0 / 1.15;
            zoom = Math.Max(0.2, Math.Min(8.0, zoom));
            dirty = true;
            Invalidate();
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing && bitmap != null)
            {
                bitmap.Dispose();
                bitmap = null;
            }
            base.Dispose(disposing);
        }
    }
}
