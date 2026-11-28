using System;
using System.Drawing;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace GrdeclPlugin
{
    /// <summary>
    /// Dockable-панель внутри Petrel: выбор deck/свойства, параметры печати,
    /// 3D-превью и сохранение STL. Все тяжёлые вычисления — в grdecl_core.dll.
    /// </summary>
    internal sealed class GrdeclPanel : UserControl
    {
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
        private readonly MeshPreview preview = new MeshPreview();
        private double[] mesh;

        public GrdeclPanel()
        {
            Dock = DockStyle.Fill;
            BuildUi();
        }

        private static Label Label(string text, int x, int y)
        {
            return new Label { Text = text, Location = new Point(x, y + 3), AutoSize = true };
        }

        private void BuildUi()
        {
            var split = new SplitContainer
            {
                Dock = DockStyle.Fill,
                Orientation = Orientation.Vertical,
                SplitterDistance = 350
            };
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

            saveButton.Text = "Сохранить STL";
            saveButton.Location = new Point(170, 224);
            saveButton.Size = new Size(150, 30);
            saveButton.Click += SaveStlClick;
            left.Controls.Add(saveButton);

            logBox.Location = new Point(10, 266);
            logBox.Size = new Size(330, 150);
            logBox.Multiline = true;
            logBox.ReadOnly = true;
            logBox.ScrollBars = ScrollBars.Vertical;
            left.Controls.Add(logBox);

            split.Panel1.Controls.Add(left);
            split.Panel2.Controls.Add(preview);
            Controls.Add(split);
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
                largest_body_only = largestCheck.Checked ? 1 : 0
            };

            buildButton.Enabled = false;
            Log("Строим печатную модель...");
            Task.Run(() =>
            {
                try
                {
                    int triangles;
                    double[] built = NativeCore.BuildMesh(deck, property, "FLUIDS",
                                                          options, out triangles);
                    BeginInvoke(new Action(() =>
                    {
                        mesh = built;
                        preview.SetMesh(built);
                        Log("Готово: " + triangles + " треугольников.");
                    }));
                }
                catch (Exception ex)
                {
                    BeginInvoke(new Action(() => Log("Ошибка: " + ex.Message)));
                }
                finally
                {
                    BeginInvoke(new Action(() => buildButton.Enabled = true));
                }
            });
        }

        private void SaveStlClick(object sender, EventArgs e)
        {
            if (mesh == null)
            {
                Log("Сначала постройте модель.");
                return;
            }
            using (var dialog = new SaveFileDialog())
            {
                dialog.Filter = "STL files (*.stl)|*.stl|All files|*.*";
                dialog.FileName = "grdecl_print.stl";
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                try
                {
                    NativeCore.WriteStl(dialog.FileName, mesh);
                    Log("STL сохранён: " + dialog.FileName);
                }
                catch (Exception ex)
                {
                    Log("Ошибка записи STL: " + ex.Message);
                }
            }
        }
    }
}
