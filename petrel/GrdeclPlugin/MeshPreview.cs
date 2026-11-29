using System;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;

namespace GrdeclPlugin
{
    /// <summary>
    /// Простое 3D-превью без внешних библиотек: проекция треугольников и
    /// сортировка по глубине. Мышью можно вращать модель, колесом — зумить,
    /// двойным щелчком — вернуть масштаб.
    /// </summary>
    internal sealed class MeshPreview : Panel
    {
        private sealed class TriangleView
        {
            public PointF[] points;
            public double depth;
        }

        private double[] vertices;
        private double yaw = -0.7;
        private double pitch = 0.55;
        private double zoom = 1.0;
        private Point? lastMouse;
        private double centerX, centerY, centerZ;
        private double span = 1.0;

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
            DoubleClick += (s, e) => { zoom = 1.0; Invalidate(); };
            Resize += (s, e) => Invalidate();
        }

        public void SetMesh(double[] mesh)
        {
            vertices = mesh;
            RecomputeBounds();
            zoom = 1.0;
            Invalidate();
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
        }

        /// <summary>
        /// Масштаб считается от текущего размера контрола при каждой отрисовке:
        /// при стыковке панель меняет размер уже после SetMesh, и фиксированный
        /// масштаб оставлял модель крошечной в углу.
        /// </summary>
        private double FitScale()
        {
            if (span <= 1e-9) return 1.0;
            return Math.Min(Width, Height) * 0.92 / span * zoom;
        }

        private PointF Project(int offset, double scale)
        {
            double x = vertices[offset] - centerX;
            double y = vertices[offset + 1] - centerY;
            double z = vertices[offset + 2] - centerZ;

            double rx = x * Math.Cos(yaw) - y * Math.Sin(yaw);
            double ry = x * Math.Sin(yaw) + y * Math.Cos(yaw);
            double py = ry * Math.Cos(pitch) - z * Math.Sin(pitch);

            return new PointF((float)(Width / 2.0 + rx * scale),
                              (float)(Height / 2.0 - py * scale));
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            Graphics g = e.Graphics;
            g.Clear(Color.FromArgb(18, 28, 46));

            if (vertices == null || vertices.Length < 9)
            {
                using (var font = new Font(FontFamily.GenericSansSerif, 9))
                using (var brush = new SolidBrush(Color.Silver))
                    g.DrawString("Нет модели. Нажмите «Построить».", font, brush, 12, 12);
                return;
            }

            double scale = FitScale();
            var triangles = new List<TriangleView>(vertices.Length / 9);
            for (int i = 0; i + 8 < vertices.Length; i += 9)
            {
                var projected = new[]
                {
                    Project(i, scale), Project(i + 3, scale), Project(i + 6, scale)
                };
                double depth = (vertices[i + 2] + vertices[i + 5] + vertices[i + 8]) / 3.0;
                triangles.Add(new TriangleView { points = projected, depth = depth });
            }
            triangles.Sort((a, b) => a.depth.CompareTo(b.depth));

            using (var brush = new SolidBrush(Color.FromArgb(235, 226, 160, 60)))
            using (var pen = new Pen(Color.FromArgb(70, 70, 50, 30)))
            {
                foreach (var triangle in triangles)
                {
                    g.FillPolygon(brush, triangle.points);
                    g.DrawPolygon(pen, triangle.points);
                }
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
            Invalidate();
        }
    }
}
