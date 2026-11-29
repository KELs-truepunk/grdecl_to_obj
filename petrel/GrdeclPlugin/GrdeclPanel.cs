using System;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace GrdeclPlugin
{
    /// <summary>
    /// Dockable-панель внутри Petrel: выбор deck/свойства, параметры печати,
    /// 3D-превью и сохранение меша (STL/OBJ/PLY). Все тяжёлые вычисления —
    /// в grdecl_core.dll.
    /// </summary>
    internal sealed class GrdeclPanel : UserControl
    {
        private readonly SplitContainer split = new SplitContainer();
        private bool splitInitialized;
        private readonly TextBox deckBox = new TextBox();
        private readonly TextBox propertyBox = new TextBox();
        private readonly NumericUpDown codeSpin = new NumericUpDown();
        private readonly NumericUpDown sizeSpin = new NumericUpDown();
        private readonly NumericUpDown pitchSpin = new NumericUpDown();
        private readonly NumericUpDown verticalSpin = new NumericUpDown();
        private readonly CheckBox largestCheck = new CheckBox();
        private readonly TextBox logBox = new TextBox();
        private readonly Button buildButton = new Button();
        private readonly Button saveButton = new Button();
        private readonly Button cancelButton = new Button();
        private readonly ProgressBar progressBar = new ProgressBar();
        private readonly MeshPreview preview = new MeshPreview();
        private CancellationTokenSource cancellation;
        private double[] mesh;

        public GrdeclPanel()
        {
            PluginLog.Write("GrdeclPanel: конструктор");
            Dock = DockStyle.Fill;
            // Часть заголовков стыковочных вкладок Petrel берёт из Text
            // размещённого контрола, а не из ToggleWindow.ToString().
            Text = "GRDECL";
            Name = "GRDECL";
            BuildUi();
        }

        private static Label Label(string text, int x, int y)
        {
            return new Label { Text = text, Location = new Point(x, y + 3), AutoSize = true };
        }

        private void BuildUi()
        {
            split.Dock = DockStyle.Fill;
            split.Orientation = Orientation.Vertical;
            split.FixedPanel = FixedPanel.Panel1;
            split.SplitterDistance = 350;
            split.SizeChanged += (s, e) => RelayoutSplit();
            var left = new Panel { Dock = DockStyle.Fill, AutoScroll = true };

            left.Controls.Add(Label("Deck (.GRDECL):", 10, 10));
            deckBox.Location = new Point(110, 8);
            deckBox.Size = new Size(210, 22);
            left.Controls.Add(deckBox);
            left.Controls.Add(Button("...", 328, 8, 28, 22, PickDeck));

            left.Controls.Add(Label("Свойство:", 10, 40));
            propertyBox.Location = new Point(110, 38);
            propertyBox.Size = new Size(210, 22);
            left.Controls.Add(propertyBox);
            left.Controls.Add(Button("...", 328, 38, 28, 22, PickProperty));

            left.Controls.Add(Label("Код FLUIDS:", 10, 72));
            ConfigureSpin(codeSpin, 0, 100, 5, 0);
            codeSpin.Location = new Point(110, 70);
            left.Controls.Add(codeSpin);

            left.Controls.Add(Label("Размер, мм:", 10, 102));
            ConfigureSpin(sizeSpin, 10, 500, 140, 0);
            sizeSpin.Location = new Point(110, 100);
            left.Controls.Add(sizeSpin);

            left.Controls.Add(Label("Шаг, мм:", 10, 132));
            ConfigureSpin(pitchSpin, 0.1m, 10m, 0.25m, 2);
            pitchSpin.Location = new Point(110, 130);
            left.Controls.Add(pitchSpin);

            left.Controls.Add(Label("Вертикаль:", 10, 162));
            ConfigureSpin(verticalSpin, 0.01m, 20m, 1m, 2);
            verticalSpin.Location = new Point(110, 160);
            left.Controls.Add(verticalSpin);

            largestCheck.Text = "Только largest тело";
            largestCheck.Location = new Point(110, 192);
            largestCheck.Checked = true;
            largestCheck.AutoSize = true;
            left.Controls.Add(largestCheck);

            buildButton.Text = "Построить";
            buildButton.Location = new Point(10, 224);
            buildButton.Size = new Size(150, 30);
            buildButton.Click += BuildClick;
            left.Controls.Add(buildButton);

            saveButton.Text = "Сохранить...";
            saveButton.Location = new Point(170, 224);
            saveButton.Size = new Size(150, 30);
            saveButton.Enabled = false;
            saveButton.Click += SaveMeshClick;
            left.Controls.Add(saveButton);

            progressBar.Location = new Point(10, 262);
            progressBar.Size = new Size(240, 16);
            progressBar.Minimum = 0;
            progressBar.Maximum = 100;
            progressBar.Value = 0;
            left.Controls.Add(progressBar);

            cancelButton.Text = "Отмена";
            cancelButton.Location = new Point(260, 260);
            cancelButton.Size = new Size(70, 20);
            cancelButton.Enabled = false;
            cancelButton.Click += CancelClick;
            left.Controls.Add(cancelButton);

            logBox.Location = new Point(10, 290);
            logBox.Size = new Size(330, 150);
            logBox.Multiline = true;
            logBox.ReadOnly = true;
            logBox.ScrollBars = ScrollBars.Vertical;
            left.Controls.Add(logBox);

            split.Panel1.Controls.Add(left);
            preview.Dock = DockStyle.Fill;
            split.Panel2.Controls.Add(preview);
            Controls.Add(split);
        }

        /// <summary>
        /// Petrel стыкует панель произвольной ширины. При узкой панели
        /// вертикальный сплиттер оставлял превью полоской справа, поэтому
        /// ниже 700 px раскладка становится горизонтальной: контролы сверху,
        /// превью на всю ширину снизу. Порог с запасом, чтобы не мигать
        /// при перетаскивании сплиттера.
        /// </summary>
        private void RelayoutSplit()
        {
            if (split.Width <= 0 || split.Height <= 0) return;

            bool vertical = split.Width >= 700;
            Orientation wanted = vertical ? Orientation.Vertical : Orientation.Horizontal;
            if (split.Orientation != wanted)
            {
                split.Panel1MinSize = 0;
                split.Panel2MinSize = 0;
                split.Orientation = wanted;
                splitInitialized = false;
            }
            if (splitInitialized) return;

            int total = vertical ? split.Width : split.Height;
            int minimum = vertical ? 340 : 200;
            int desired = Math.Max(minimum, Math.Min(380, total / 2));
            int limit = total - (vertical ? 220 : 160);
            if (desired > limit) desired = Math.Max(minimum, limit);

            try
            {
                // Сначала сбрасываем минимумы: текущий SplitterDistance мог быть
                // меньше нового Panel1MinSize, и установка минимума бросила бы
                // исключение. Порядок: расстояние, затем ограничения.
                split.Panel1MinSize = 0;
                split.Panel2MinSize = 0;
                if (desired > 0 && desired < total)
                    split.SplitterDistance = desired;
                split.Panel1MinSize = vertical ? 320 : 160;
                split.Panel2MinSize = vertical ? 200 : 140;
                splitInitialized = true;
            }
            catch (ArgumentOutOfRangeException) { }
            catch (InvalidOperationException) { }
        }

        private static Button Button(string text, int x, int y, int w, int h, EventHandler handler)
        {
            var button = new Button { Text = text, Location = new Point(x, y), Size = new Size(w, h) };
            button.Click += handler;
            return button;
        }

        private static void ConfigureSpin(NumericUpDown spin, decimal min, decimal max,
                                          decimal value, int decimals)
        {
            spin.Minimum = min;
            spin.Maximum = max;
            spin.Value = value;
            spin.DecimalPlaces = decimals;
            spin.Size = new Size(100, 22);
        }

        private void Log(string message)
        {
            logBox.AppendText(message + Environment.NewLine);
        }

        // Фоновая задача может завершиться после закрытия панели.
        private void PostToUi(Action action)
        {
            if (IsDisposed || !IsHandleCreated) return;
            try { BeginInvoke(action); }
            catch (ObjectDisposedException) { }
            catch (InvalidOperationException) { }
        }

        private void PickDeck(object sender, EventArgs e)
        {
            using (var dialog = new OpenFileDialog())
            {
                dialog.Filter = "GRDECL files (*.GRDECL)|*.GRDECL;*.grdecl|All files|*.*";
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                deckBox.Text = dialog.FileName;
                string found = NativeCore.FindPropertyFile(dialog.FileName, "FLUIDS");
                if (!string.IsNullOrEmpty(found)) propertyBox.Text = found;
                else Log("FLUIDS не найден рядом с deck — выберите файл вручную.");
            }
        }

        private void PickProperty(object sender, EventArgs e)
        {
            using (var dialog = new OpenFileDialog())
            {
                dialog.Filter = "GRDECL files (*.GRDECL)|*.GRDECL;*.grdecl|All files|*.*";
                if (dialog.ShowDialog(this) == DialogResult.OK)
                    propertyBox.Text = dialog.FileName;
            }
        }

        private void BuildClick(object sender, EventArgs e)
        {
            string deck = deckBox.Text;
            string property = propertyBox.Text;
            if (!File.Exists(deck) || !File.Exists(property))
            {
                Log("Укажите существующие файлы deck и свойства.");
                return;
            }

            var options = new NativeCore.PrintOptions
            {
                code = (int)codeSpin.Value,
                size_mm = (double)sizeSpin.Value,
                pitch_mm = (double)pitchSpin.Value,
                vertical_scale = (double)verticalSpin.Value,
                largest_body_only = largestCheck.Checked ? 1 : 0,
                layer_pitch_mm = 0.0,
                progress = IntPtr.Zero,
                user_data = IntPtr.Zero
            };

            cancellation?.Dispose();
            cancellation = new CancellationTokenSource();
            var token = cancellation.Token;
            double lastFraction = -0.01;
            string lastStage = string.Empty;
            NativeCore.ProgressCallback onProgress = (fraction, stage, _) =>
            {
                // Проверка идёт прямо в рабочем потоке: отмена должна быстро
                // дойти до ядра, а не ждать очереди BeginInvoke.
                if (token.IsCancellationRequested) return 0;
                if (fraction - lastFraction < 0.01 && stage == lastStage) return 1;
                lastFraction = fraction;
                lastStage = stage;
                PostToUi(() => progressBar.Value = (int)(fraction * 100));
                return 1;
            };

            buildButton.Enabled = false;
            cancelButton.Enabled = true;
            progressBar.Value = 0;
            Log("Строим печатную модель...");
            Task.Run(() =>
            {
                try
                {
                    int triangles;
                    double[] built = NativeCore.BuildMesh(deck, property, "FLUIDS",
                                                          options, out triangles,
                                                          onProgress);
                    PostToUi(() =>
                    {
                        mesh = built;
                        preview.SetMesh(built);
                        progressBar.Value = 100;
                        saveButton.Enabled = true;
                        Log("Готово: " + triangles + " треугольников.");
                    });
                }
                catch (NativeCore.BuildCancelledException)
                {
                    PostToUi(() =>
                    {
                        progressBar.Value = 0;
                        Log("Отменено.");
                    });
                }
                catch (Exception ex)
                {
                    PostToUi(() =>
                    {
                        progressBar.Value = 0;
                        Log("Ошибка: " + ex.Message);
                    });
                }
                finally
                {
                    PostToUi(() =>
                    {
                        buildButton.Enabled = true;
                        cancelButton.Enabled = false;
                    });
                }
            });
        }

        private void CancelClick(object sender, EventArgs e)
        {
            cancellation?.Cancel();
            Log("Отмена запрошена...");
        }

        private void SaveMeshClick(object sender, EventArgs e)
        {
            if (mesh == null)
            {
                Log("Сначала постройте модель.");
                return;
            }
            using (var dialog = new SaveFileDialog())
            {
                dialog.Filter = "STL (*.stl)|*.stl|OBJ (*.obj)|*.obj|PLY (*.ply)|*.ply";
                dialog.FilterIndex = 1;
                dialog.FileName = "grdecl_print.stl";
                dialog.AddExtension = true;
                if (dialog.ShowDialog(this) != DialogResult.OK) return;

                string path = dialog.FileName;
                string extension = Path.GetExtension(path).ToLowerInvariant();
                try
                {
                    switch (extension)
                    {
                        case ".obj":
                            NativeCore.WriteObj(path, mesh);
                            break;
                        case ".ply":
                            NativeCore.WritePly(path, mesh);
                            break;
                        default:
                            NativeCore.WriteStl(path, mesh);
                            break;
                    }
                    Log("Сохранено: " + path);
                }
                catch (Exception ex)
                {
                    Log("Ошибка записи: " + ex.Message);
                }
            }
        }
    }
}
