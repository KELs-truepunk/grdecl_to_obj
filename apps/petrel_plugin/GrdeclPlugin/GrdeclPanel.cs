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
    /// 3D-превью, редактор меша и сохранение STL/OBJ/PLY. Все тяжёлые
    /// вычисления выполняет grdecl_core.dll; панель только раскладывает UI.
    ///
    /// Вкладки повторяют Qt-просмотрщик по смыслу: «Данные», «Параметры»,
    /// «Редактор», «Экспорт». Внизу — общий прогресс, отмена и лог.
    /// </summary>
    internal sealed class GrdeclPanel : UserControl
    {
        /// <summary>Элемент списка кодов свойства: код + активные/всего ячеек.</summary>
        private sealed class CodeChoice
        {
            public int Code;
            public int Total;
            public int Active;

            public override string ToString()
            {
                return Code.ToString() + " — " + Active.ToString("N0") +
                       " акт. / " + Total.ToString("N0");
            }
        }

        private readonly SplitContainer split = new SplitContainer();
        private bool splitInitialized;

        private readonly TextBox deckBox = new TextBox();
        private readonly TextBox propertyBox = new TextBox();
        private readonly ComboBox importModeCombo = new ComboBox();
        private readonly NumericUpDown zScaleSpin = new NumericUpDown();
        private readonly CheckBox reservoirCheck = new CheckBox();
        private readonly ComboBox keywordCombo = new ComboBox();
        private readonly ComboBox codeCombo = new ComboBox();
        private readonly CheckBox allCellsCheck = new CheckBox();
        private readonly ComboBox formatCombo = new ComboBox();

        private readonly NumericUpDown sizeSpin = new NumericUpDown();
        private readonly NumericUpDown pitchXySpin = new NumericUpDown();
        private readonly NumericUpDown pitchZSpin = new NumericUpDown();
        private readonly NumericUpDown verticalSpin = new NumericUpDown();
        private readonly CheckBox largestCheck = new CheckBox();

        private readonly NumericUpDown shiftSpin = new NumericUpDown();
        private readonly NumericUpDown clipSpin = new NumericUpDown();
        private readonly NumericUpDown minPartSpin = new NumericUpDown();
        private readonly NumericUpDown smoothIterSpin = new NumericUpDown();
        private readonly NumericUpDown smoothStrengthSpin = new NumericUpDown();
        private readonly CheckBox showAxesCheck = new CheckBox();

        private readonly Button buildButton = new Button();
        private readonly Button cancelButton = new Button();
        private readonly Button saveButton = new Button();
        private readonly Button undoButton = new Button();
        private readonly Button redoButton = new Button();
        private readonly Button resetButton = new Button();

        private readonly ProgressBar progressBar = new ProgressBar();
        private readonly Label statusLabel = new Label();
        private readonly Label stageLabel = new Label();
        private readonly Label editorStatus = new Label();
        private readonly RichTextBox logBox = new RichTextBox();
        private readonly MeshPreview preview = new MeshPreview();

        private CancellationTokenSource cancellation;
        private IntPtr model = IntPtr.Zero;
        private IntPtr gridModel = IntPtr.Zero;
        private float[] gridVertices;
        private float[] gridScalars;
        private int gridCells;
        private NativeCore.GridStats lastGridStats;
        private bool hasGrid;
        private bool GridMode { get { return importModeCombo.SelectedIndex == 0; } }
        private double[] mesh;
        private NativeCore.Stats lastStats;
        private bool hasModel;
        private bool busy;
        private int codesRequest;
        private bool layerPitchUserSet;
        private bool syncingLayerPitch;

        public GrdeclPanel()
        {
            PluginLog.Write("GrdeclPanel: конструктор");
            Dock = DockStyle.Fill;
            // Часть заголовков стыковочных вкладок Petrel берёт из Text
            // размещённого контрола, а не из ToggleWindow.ToString().
            Text = "GRDECL";
            Name = "GRDECL";
            BuildUi();
            UpdateModeUi();
            UpdateStatus(null);
            UpdateBuildButton();
        }

        // ---------------------------------------------------------------- UI

        private void BuildUi()
        {
            split.Dock = DockStyle.Fill;
            split.Orientation = Orientation.Vertical;
            split.FixedPanel = FixedPanel.Panel1;
            split.SplitterDistance = 360;
            split.SizeChanged += (s, e) => RelayoutSplit();

            split.Panel1.Controls.Add(BuildLeftPanel());
            preview.Dock = DockStyle.Fill;
            split.Panel2.Controls.Add(preview);
            Controls.Add(split);
        }

        private Control BuildLeftPanel()
        {
            var root = new Panel { Dock = DockStyle.Fill };

            var tabs = new TabControl { Dock = DockStyle.Fill };
            tabs.TabPages.Add(BuildDataTab());
            tabs.TabPages.Add(BuildPrintTab());
            tabs.TabPages.Add(BuildEditorTab());
            tabs.TabPages.Add(BuildExportTab());

            var bottom = new Panel
            {
                Dock = DockStyle.Bottom,
                Height = 226,
                Padding = new Padding(6, 4, 6, 6)
            };

            logBox.Dock = DockStyle.Fill;
            logBox.Multiline = true;
            logBox.ReadOnly = true;
            logBox.ScrollBars = RichTextBoxScrollBars.Vertical;
            logBox.BackColor = SystemColors.Window;

            var statusLabelHost = new Panel { Dock = DockStyle.Top, Height = 104 };
            statusLabel.Dock = DockStyle.Fill;
            statusLabel.AutoSize = false;
            statusLabel.TextAlign = ContentAlignment.MiddleLeft;
            statusLabel.Text = "Модель не загружена";
            stageLabel.Dock = DockStyle.Bottom;
            stageLabel.Height = 17;
            stageLabel.AutoSize = false;
            stageLabel.ForeColor = SystemColors.GrayText;
            stageLabel.TextAlign = ContentAlignment.MiddleLeft;
            stageLabel.Text = "";
            statusLabelHost.Controls.Add(statusLabel);
            statusLabelHost.Controls.Add(stageLabel);

            var progressRow = new Panel { Dock = DockStyle.Bottom, Height = 26 };
            progressBar.Dock = DockStyle.Fill;
            progressBar.Minimum = 0;
            progressBar.Maximum = 100;
            progressBar.Value = 0;
            cancelButton.Text = "Отмена";
            cancelButton.Dock = DockStyle.Right;
            cancelButton.Width = 74;
            cancelButton.Enabled = false;
            cancelButton.Click += CancelClick;
            progressRow.Controls.Add(progressBar);
            progressRow.Controls.Add(cancelButton);

            // Порядок добавления задаёт Dock: сначала Fill, затем края.
            bottom.Controls.Add(logBox);
            bottom.Controls.Add(progressRow);
            bottom.Controls.Add(statusLabelHost);

            root.Controls.Add(tabs);
            root.Controls.Add(bottom);
            return root;
        }

        private TabPage BuildDataTab()
        {
            var page = NewTab("Данные");
            var table = NewTable(page);

            importModeCombo.DropDownStyle = ComboBoxStyle.DropDownList;
            importModeCombo.Items.Add("Обычная сетка");
            importModeCombo.Items.Add("Модель для печати");
            importModeCombo.SelectedIndex = 0;
            importModeCombo.SelectedIndexChanged += (s, e) => UpdateModeUi();
            AddField(table, "Режим:", importModeCombo);

            deckBox.ReadOnly = true;
            propertyBox.ReadOnly = true;
            AddField(table, "Deck:", PathRow(deckBox, PickDeck));
            AddField(table, "Свойство:", PathRow(propertyBox, PickProperty));
            AddField(table, "Keyword:", keywordCombo);
            AddField(table, "Код:", codeCombo);

            allCellsCheck.Text = "Все активные ячейки (ACTNUM)";
            allCellsCheck.AutoSize = true;
            allCellsCheck.CheckedChanged += (s, e) =>
            {
                codeCombo.Enabled = !allCellsCheck.Checked;
                keywordCombo.Enabled = !allCellsCheck.Checked;
                if (!allCellsCheck.Checked) RefreshCodesAsync();
                UpdateBuildButton();
            };
            AddWide(table, allCellsCheck);

            keywordCombo.SelectedIndexChanged += (s, e) => RefreshCodesAsync();
            deckBox.TextChanged += (s, e) => UpdateBuildButton();
            propertyBox.TextChanged += (s, e) => UpdateBuildButton();
            deckBox.Leave += (s, e) => OnDeckChanged();
            propertyBox.Leave += (s, e) => PopulateKeywords();

            buildButton.Text = "Построить печатную модель";
            buildButton.Height = 32;
            buildButton.Enabled = false;
            buildButton.Click += BuildClick;
            AddWide(table, buildButton);

            var refresh = new Button { Text = "Обновить свойства и коды" };
            refresh.Click += (s, e) => PopulateKeywords();
            AddWide(table, refresh);

            AddWide(table, HintLabel(
                "Файл свойства ищется рядом с deck в paramaters/ или parameters/. " +
                "Если FLUIDS нет, выберите другой keyword вручную."));

            showAxesCheck.Text = "Показывать оси XYZ";
            showAxesCheck.AutoSize = true;
            showAxesCheck.Checked = preview.ShowAxes;
            showAxesCheck.CheckedChanged += (s, e) => preview.ShowAxes = showAxesCheck.Checked;
            AddWide(table, showAxesCheck);

            ConfigureSpin(zScaleSpin, 1m, 50m, 1m, 2);
            AddField(table, "Z-Scale:", zScaleSpin);
            reservoirCheck.Text = "Только коллектор (FLUIDS=5)";
            reservoirCheck.AutoSize = true;
            AddWide(table, reservoirCheck);
            return page;
        }

        private TabPage BuildPrintTab()
        {
            var page = NewTab("Параметры");
            var table = NewTable(page);

            ConfigureSpin(sizeSpin, 10m, 1000m, 140m, 1);
            ConfigureSpin(pitchXySpin, 0.1m, 10m, 0.25m, 2);
            ConfigureSpin(pitchZSpin, 0m, 10m, 0m, 2);
            ConfigureSpin(verticalSpin, 0.01m, 20m, 1m, 2);

            // Как в Qt: пока пользователь не тронул шаг Z, он повторяет XY.
            pitchXySpin.ValueChanged += (s, e) =>
            {
                if (layerPitchUserSet) return;
                syncingLayerPitch = true;
                pitchZSpin.Value = pitchXySpin.Value;
                syncingLayerPitch = false;
            };
            pitchZSpin.ValueChanged += (s, e) =>
            {
                if (!syncingLayerPitch) layerPitchUserSet = true;
            };
            pitchZSpin.Value = pitchXySpin.Value;
            layerPitchUserSet = false;

            AddField(table, "Размер, мм:", sizeSpin);
            AddField(table, "Шаг XY, мм:", pitchXySpin);
            AddField(table, "Шаг Z, мм:", pitchZSpin);
            AddField(table, "Вертикаль:", verticalSpin);

            largestCheck.Text = "Только самое большое тело";
            largestCheck.Checked = true;
            largestCheck.AutoSize = true;
            AddWide(table, largestCheck);

            AddWide(table, HintLabel("Шаг Z = 0 означает «как шаг XY»; пока поле не тронуто, оно повторяет шаг XY."));
            return page;
        }

        private TabPage BuildEditorTab()
        {
            var page = NewTab("Редактор");
            var table = NewTable(page);

            undoButton.Text = "Отменить";
            redoButton.Text = "Вернуть";
            resetButton.Text = "Сброс";
            undoButton.Click += async (s, e) =>
            {
                if (GridMode && hasGrid) await RunGridOp(NativeCore.GridUndo, "Отмена правки", "Правка отменена.");
                else await RunModelOp(() => NativeCore.Undo(model), "Отмена правки", "Правка отменена.");
            };
            redoButton.Click += async (s, e) =>
            {
                if (GridMode && hasGrid) await RunGridOp(NativeCore.GridRedo, "Возврат правки", "Правка возвращена.");
                else await RunModelOp(() => NativeCore.Redo(model), "Возврат правки", "Правка возвращена.");
            };
            resetButton.Click += async (s, e) =>
            {
                if (GridMode && hasGrid) await RunGridOp(NativeCore.GridReset, "Сброс правок", "Правки сброшены.");
                else await RunModelOp(() => NativeCore.Reset(model), "Сброс правок", "Правки сброшены.");
            };

            var undoRow = new FlowLayoutPanel
            {
                AutoSize = true,
                Dock = DockStyle.Fill,
                WrapContents = false
            };
            undoRow.Controls.Add(undoButton);
            undoRow.Controls.Add(redoButton);
            undoRow.Controls.Add(resetButton);
            AddWide(table, undoRow);

            ConfigureSpin(shiftSpin, -100000m, 100000m, 0m, 2);
            var shiftRow = NumberButtonRow(shiftSpin, "Сдвинуть",
                async (s, e) => await RunEdit(NativeCore.EditTranslate,
                    0.0, 0.0, (double)shiftSpin.Value, 0.0, "Сдвиг по Z"));
            AddField(table, "Сдвиг Z, мм:", shiftRow);

            var rotate = new Button { Text = "Повернуть 90° вокруг Z" };
            rotate.Click += async (s, e) => await RunEdit(NativeCore.EditRotate,
                2.0, 90.0, 0.0, 0.0, "Поворот вокруг Z");
            AddWide(table, rotate);

            var placeRow = new FlowLayoutPanel
            {
                AutoSize = true,
                Dock = DockStyle.Fill,
                WrapContents = false
            };
            var tableButton = new Button { Text = "На стол" };
            tableButton.Click += async (s, e) => await RunEdit(
                NativeCore.EditPlaceOnTable, 0, 0, 0, 0, "Модель на стол");
            var centerButton = new Button { Text = "Центр XY" };
            centerButton.Click += async (s, e) => await RunEdit(
                NativeCore.EditCenterXy, 0, 0, 0, 0, "Центрирование XY");
            placeRow.Controls.Add(tableButton);
            placeRow.Controls.Add(centerButton);
            AddWide(table, placeRow);

            ConfigureSpin(clipSpin, -100000m, 100000m, 0m, 2);
            var clipRow = NumberButtonRow(clipSpin, "Отсечь",
                async (s, e) => await RunEdit(NativeCore.EditClip,
                    0.0, 0.0, 1.0, (double)clipSpin.Value, "Отсечение Z"));
            AddField(table, "Отсечь Z >:", clipRow);

            var largest = new Button { Text = "Оставить самое большое тело" };
            largest.Click += async (s, e) => await RunEdit(
                NativeCore.EditKeepLargest, 0, 0, 0, 0, "Поиск largest тела");
            AddWide(table, largest);

            ConfigureSpin(minPartSpin, 1m, 100000000m, 100m, 0);
            var removeRow = NumberButtonRow(minPartSpin, "Удалить",
                async (s, e) => await RunEdit(NativeCore.EditRemoveSmall,
                    (double)minPartSpin.Value, 0.0, 0.0, 0.0, "Удаление мелких тел"));
            AddField(table, "Мин. тело, трианг.:", removeRow);

            // Taubin-сглаживание печатного меша: как в Qt, 1–20 итераций.
            ConfigureSpin(smoothIterSpin, 1m, 20m, 2m, 0);
            ConfigureSpin(smoothStrengthSpin, 0.05m, 1m, 0.5m, 2);
            var smoothRow = new FlowLayoutPanel
            {
                AutoSize = true,
                Dock = DockStyle.Fill,
                WrapContents = false
            };
            smoothRow.Controls.Add(smoothIterSpin);
            smoothRow.Controls.Add(smoothStrengthSpin);
            var smoothButton = new Button { Text = "Сгладить поверхность" };
            smoothButton.Click += async (s, e) => await RunEdit(
                NativeCore.EditSmooth,
                (double)smoothIterSpin.Value, (double)smoothStrengthSpin.Value,
                0.0, 0.0, "Сглаживание поверхности");
            smoothRow.Controls.Add(smoothButton);
            AddWide(table, smoothRow);
            AddWide(table, HintLabel(
                "Сглаживание работает только для печатной модели; watertight сохраняется."));

            editorStatus.AutoSize = false;
            editorStatus.Height = 72;
            editorStatus.Dock = DockStyle.Fill;
            editorStatus.Text = "Редактор: модель не загружена";
            AddWide(table, editorStatus, 76F);
            return page;
        }

        private TabPage BuildExportTab()
        {
            var page = NewTab("Экспорт");
            var table = NewTable(page);

            formatCombo.DropDownStyle = ComboBoxStyle.DropDownList;
            formatCombo.SelectedIndexChanged += (s, e) => UpdateSaveButton();
            AddField(table, "Формат:", formatCombo);

            saveButton.Text = "Сохранить...";
            saveButton.Enabled = false;
            saveButton.Click += SaveMeshClick;
            AddWide(table, saveButton);

            AddWide(table, HintLabel(
                "Экспортируется текущее состояние после правок: " +
                "сдвиг, поворот, отсечение и удаление тел."));
            return page;
        }

        private static TabPage NewTab(string title)
        {
            return new TabPage(title) { Padding = new Padding(0), UseVisualStyleBackColor = true };
        }

        private static TableLayoutPanel NewTable(TabPage page)
        {
            var table = new TableLayoutPanel
            {
                Dock = DockStyle.Fill,
                AutoScroll = true,
                ColumnCount = 2,
                Padding = new Padding(8)
            };
            table.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 40f));
            table.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 60f));
            // Раньше таблица создавалась, но не добавлялась на вкладку —
            // контролы создавались, но вкладка оставалась пустой.
            page.Controls.Add(table);
            return table;
        }

        private static Label FieldLabel(string text)
        {
            return new Label
            {
                Text = text,
                AutoSize = true,
                Anchor = AnchorStyles.Left,
                Margin = new Padding(3, 7, 6, 6)
            };
        }

        private static Label HintLabel(string text)
        {
            return new Label
            {
                Text = text,
                AutoSize = true,
                MaximumSize = new Size(320, 0),
                ForeColor = SystemColors.GrayText,
                Margin = new Padding(3, 10, 3, 6)
            };
        }

        private static Control NumberButtonRow(NumericUpDown spin, string caption,
                                               EventHandler handler)
        {
            var host = new Panel { Dock = DockStyle.Fill, Height = 28 };
            var button = new Button { Text = caption, Dock = DockStyle.Right, Width = 82 };
            button.Click += handler;
            spin.Dock = DockStyle.Fill;
            host.Controls.Add(spin);
            host.Controls.Add(button);
            return host;
        }

        private static Control PathRow(TextBox box, EventHandler pick)
        {
            var host = new Panel { Dock = DockStyle.Fill, Height = 28 };
            var button = new Button { Text = "...", Dock = DockStyle.Right, Width = 30 };
            button.Click += pick;
            box.Dock = DockStyle.Fill;
            host.Controls.Add(box);
            host.Controls.Add(button);
            return host;
        }

        private static void AddField(TableLayoutPanel table, string caption,
                                     Control control)
        {
            int row = table.RowCount;
            table.RowCount = row + 1;
            // Dock(Fill) в строке AutoSize не даёт контролу высоты — кнопки и
            // списки просто исчезали. Фиксируем высоту строки явно.
            table.RowStyles.Add(new RowStyle(SizeType.Absolute, 38F));
            table.Controls.Add(FieldLabel(caption), 0, row);
            control.Dock = DockStyle.Fill;
            control.Margin = new Padding(3, 4, 3, 6);
            table.Controls.Add(control, 1, row);
        }

        private static void AddWide(TableLayoutPanel table, Control control,
                                    float height = 42F)
        {
            int row = table.RowCount;
            table.RowCount = row + 1;
            table.RowStyles.Add(new RowStyle(SizeType.Absolute, height));
            control.Dock = DockStyle.Fill;
            control.Margin = new Padding(3, 6, 3, 6);
            table.Controls.Add(control, 0, row);
            table.SetColumnSpan(control, 2);
        }

        private static void ConfigureSpin(NumericUpDown spin, decimal min, decimal max,
                                          decimal value, int decimals)
        {
            spin.Minimum = min;
            spin.Maximum = max;
            spin.Value = value;
            spin.DecimalPlaces = decimals;
            spin.ThousandsSeparator = true;
        }

        /// <summary>
        /// Petrel стыкует панель произвольной ширины. При узкой панели
        /// вертикальный сплиттер оставлял превью полоской справа, поэтому
        /// ниже 700 px раскладка становится горизонтальной: контролы сверху,
        /// превью на всю ширину снизу.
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
            int minimum = vertical ? 340 : 260;
            int desired = Math.Max(minimum, Math.Min(420, total / 2));
            int limit = total - (vertical ? 220 : 160);
            if (desired > limit) desired = Math.Max(minimum, limit);

            try
            {
                split.Panel1MinSize = 0;
                split.Panel2MinSize = 0;
                if (desired > 0 && desired < total)
                    split.SplitterDistance = desired;
                split.Panel1MinSize = vertical ? 330 : 220;
                split.Panel2MinSize = vertical ? 200 : 140;
                splitInitialized = true;
            }
            catch (ArgumentOutOfRangeException) { }
            catch (InvalidOperationException) { }
        }

        // ------------------------------------------------------------ события

        private void Log(string message)
        {
            PostToUi(() =>
            {
                logBox.SelectionStart = logBox.TextLength;
                logBox.SelectionLength = 0;
                logBox.SelectionColor = SystemColors.WindowText;
                logBox.AppendText(message + Environment.NewLine);
                logBox.ScrollToCaret();
            });
        }

        private void LogError(string message)
        {
            PostToUi(() =>
            {
                logBox.SelectionStart = logBox.TextLength;
                logBox.SelectionLength = 0;
                logBox.SelectionColor = Color.FromArgb(190, 45, 45);
                logBox.AppendText(message + Environment.NewLine);
                logBox.SelectionColor = SystemColors.WindowText;
                logBox.ScrollToCaret();
            });
        }

        /// <summary>Те же подписи стадий, что показывает Qt-просмотрщик.</summary>
        private static string StageLabel(string stage)
        {
            if (string.IsNullOrEmpty(stage)) return "";
            if (stage == "load") return "Чтение deck...";
            if (stage == "load property") return "Чтение свойства...";
            if (stage.StartsWith("parse", StringComparison.Ordinal))
                return "Разбор данных...";
            if (stage == "select") return "Выбор ячеек...";
            if (stage == "rasterize") return "Дискретизация...";
            if (stage == "components") return "Поиск связных тел...";
            if (stage == "polygonize") return "Построение поверхности...";
            return stage;
        }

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
                OnDeckChanged();
            }
        }

        private void PickProperty(object sender, EventArgs e)
        {
            using (var dialog = new OpenFileDialog())
            {
                dialog.Filter = "GRDECL files (*.GRDECL)|*.GRDECL;*.grdecl|All files|*.*";
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                propertyBox.Text = dialog.FileName;
                PopulateKeywords();
            }
        }

        private void OnDeckChanged()
        {
            string deck = deckBox.Text.Trim();
            if (!File.Exists(deck)) return;
            string found = NativeCore.FindPropertyFile(deck, "FLUIDS");
            if (string.IsNullOrEmpty(found))
            {
                found = NativeCore.FindPropertyFile(deck, "PORO");
            }
            if (!string.IsNullOrEmpty(found))
            {
                propertyBox.Text = found;
            }
            else
            {
                LogError("FLUIDS/PORO не найден рядом с deck — выберите файл свойства вручную.");
            }
            PopulateKeywords();
        }

        private void PopulateKeywords()
        {
            string property = propertyBox.Text.Trim();
            keywordCombo.Items.Clear();
            if (!File.Exists(property))
            {
                codeCombo.Items.Clear();
                UpdateBuildButton();
                return;
            }

            string[] keywords;
            try
            {
                keywords = NativeCore.ListKeywords(property);
            }
            catch (Exception ex)
            {
                LogError("Ошибка чтения свойства: " + ex.Message);
                keywords = new string[0];
            }
            if (keywords.Length == 0)
            {
                LogError("В файле свойства не найдены FLUIDS/SAT_ZONES/SATNUM/PORO.");
                keywords = new[] { "FLUIDS" };
            }
            keywordCombo.Items.AddRange(keywords);
            int index = Array.IndexOf(keywords, "FLUIDS");
            keywordCombo.SelectedIndex = index >= 0 ? index : 0;
            RefreshCodesAsync();
        }

        private void RefreshCodesAsync()
        {
            string deck = deckBox.Text.Trim();
            string property = propertyBox.Text.Trim();
            string keyword = keywordCombo.SelectedItem as string;
            if (!File.Exists(deck) || allCellsCheck.Checked ||
                !File.Exists(property) || string.IsNullOrEmpty(keyword))
            {
                codeCombo.Items.Clear();
                UpdateBuildButton();
                return;
            }

            int generation = ++codesRequest;
            codeCombo.Items.Clear();
            codeCombo.Items.Add(new CodeChoice { Code = 5 });
            codeCombo.SelectedIndex = 0;
            codeCombo.Enabled = false;
            UpdateBuildButton();

            Task.Run(() => NativeCore.ListCodes(deck, property, keyword))
                .ContinueWith(task => PostToUi(() =>
                {
                    if (generation != codesRequest) return;
                    codeCombo.Items.Clear();
                    codeCombo.Enabled = true;
                    if (task.IsFaulted)
                    {
                        codeCombo.Items.Add(new CodeChoice { Code = 5 });
                        codeCombo.SelectedIndex = 0;
                        UpdateBuildButton();
                        LogError("Не удалось прочитать коды: " + task.Exception.GetBaseException().Message);
                        return;
                    }
                    if (task.Result.Length == 0)
                    {
                        codeCombo.Items.Add(new CodeChoice { Code = 5 });
                        codeCombo.SelectedIndex = 0;
                        UpdateBuildButton();
                        LogError("Коды свойства не найдены, используется 5.");
                        return;
                    }
                    foreach (var info in task.Result)
                    {
                        codeCombo.Items.Add(new CodeChoice
                        {
                            Code = info.code,
                            Total = info.total_cells,
                            Active = info.active_cells
                        });
                    }
                    SelectDefaultCode();
                }));
        }

        /// <summary>
        /// Как в Qt: код 5 — эталон печати; если его нет, берём код с максимальным
        /// числом активных ячеек. Список кодов приходит отсортированным по коду,
        /// поэтому просто SelectedIndex = 0 был бы неверным.
        /// </summary>
        private void SelectDefaultCode()
        {
            int code5 = -1;
            int largest = 0;
            int bestActive = -1;
            for (int i = 0; i < codeCombo.Items.Count; ++i)
            {
                var choice = codeCombo.Items[i] as CodeChoice;
                if (choice == null) continue;
                if (choice.Code == 5) code5 = i;
                if (choice.Active > bestActive)
                {
                    bestActive = choice.Active;
                    largest = i;
                }
            }
            codeCombo.SelectedIndex = code5 >= 0 ? code5 : Math.Max(0, largest);
            UpdateBuildButton();
        }

        private void UpdateModeUi()
        {
            bool grid = GridMode;
            zScaleSpin.Enabled = grid;
            reservoirCheck.Enabled = grid;
            allCellsCheck.Enabled = !grid;
            keywordCombo.Enabled = !grid && !allCellsCheck.Checked;
            codeCombo.Enabled = !grid && !allCellsCheck.Checked;
            buildButton.Text = grid ? "Открыть сетку" : "Построить печатную модель";
            formatCombo.Items.Clear();
            if (grid)
            {
                formatCombo.Items.Add("STL (сетка)");
                formatCombo.Items.Add("OBJ (сетка)");
                formatCombo.Items.Add("PLY (сетка)");
                formatCombo.Items.Add("VTK (сетка)");
                formatCombo.Items.Add("VTU (сетка)");
            }
            else
            {
                formatCombo.Items.Add("STL (печать)");
                formatCombo.Items.Add("OBJ (печать)");
                formatCombo.Items.Add("PLY (печать)");
            }
            formatCombo.SelectedIndex = 0;
            if (grid && hasGrid)
                preview.SetGrid(gridVertices, gridScalars, gridCells);
            else if (!grid && hasModel)
                preview.SetMesh(mesh);
            else
                preview.SetMesh(null);
            UpdateBuildButton();
        }

        private void UpdateBuildButton()
        {
            bool grid = GridMode;
            bool allCells = allCellsCheck.Checked;
            bool ready = !busy && File.Exists(deckBox.Text.Trim()) &&
                         (grid || allCells ||
                          (File.Exists(propertyBox.Text.Trim()) &&
                           keywordCombo.SelectedItem is string &&
                           codeCombo.SelectedItem is CodeChoice));
            buildButton.Enabled = ready;
        }

        private NativeCore.PrintOptions ReadOptions()
        {
            var code = codeCombo.SelectedItem as CodeChoice;
            bool allCells = allCellsCheck.Checked;
            return new NativeCore.PrintOptions
            {
                code = allCells ? -1 : (code != null ? code.Code : 5),
                size_mm = (double)sizeSpin.Value,
                pitch_mm = (double)pitchXySpin.Value,
                vertical_scale = (double)verticalSpin.Value,
                largest_body_only = largestCheck.Checked ? 1 : 0,
                layer_pitch_mm = (double)pitchZSpin.Value,
                progress = IntPtr.Zero,
                user_data = IntPtr.Zero,
                all_cells = allCells ? 1 : 0
            };
        }

        private async Task BuildGridClick()
        {
            string deck = deckBox.Text.Trim();
            if (!File.Exists(deck))
            {
                LogError("Укажите существующий .GRDECL.");
                return;
            }
            SetBusy(true);
            IntPtr created = IntPtr.Zero;
            try
            {
                float[] vertices = null;
                float[] scalars = null;
                int cells = 0;
                int scalarCount = 0;
                NativeCore.GridStats stats = default(NativeCore.GridStats);
                string property = propertyBox.Text.Trim();
                string keyword = keywordCombo.SelectedItem as string;
                double zScale = (double)zScaleSpin.Value;
                bool reservoir = reservoirCheck.Checked;

                await Task.Run(() =>
                {
                    created = NativeCore.CreateGridModel();
                    NativeCore.LoadGrid(created, deck, property, keyword,
                                        zScale, reservoir);
                    vertices = NativeCore.GridVertices(created, out cells);
                    scalars = NativeCore.GridScalars(created, out scalarCount);
                    stats = NativeCore.GridModelStats(created);
                });

                NativeCore.DestroyGridModel(gridModel);
                gridModel = created;
                created = IntPtr.Zero;
                gridVertices = vertices;
                gridScalars = scalars;
                gridCells = cells;
                hasGrid = gridVertices != null && gridCells > 0;
                lastGridStats = stats;
                preview.SetGrid(gridVertices, gridScalars, gridCells);
                UpdateGridStatus();
                Log("Сетка загружена: " + stats.active_cells.ToString("N0") +
                    " активных ячеек из " + stats.total_cells.ToString("N0") + ".");
            }
            catch (Exception ex)
            {
                LogError("Ошибка загрузки сетки: " + ex.Message);
            }
            finally
            {
                NativeCore.DestroyGridModel(created);
                SetBusy(false);
            }
        }

        private void UpdateGridStatus()
        {
            if (!hasGrid)
            {
                statusLabel.Text = "Модель не загружена";
                editorStatus.Text = "Редактор: сетка не загружена";
                UpdateEditorButtons();
                return;
            }
            var s = lastGridStats;
            statusLabel.Text = string.Format(
                "Обычная сетка\nРазмерность: {0} × {1} × {2}\n" +
                "Ячеек: {3:N0} / {4:N0}\nГабариты: {5:F1} × {6:F1} × {7:F1}",
                s.dim_x, s.dim_y, s.dim_z, s.active_cells, s.total_cells,
                s.max_x - s.min_x, s.max_y - s.min_y, s.max_z - s.min_z);
            editorStatus.Text = string.Format(
                "Редактор: сетка, {0:N0} ячеек", s.active_cells);
            UpdateEditorButtons();
        }

        private void RefreshGrid(string message)
        {
            if (!hasGrid) return;
            int cells = 0;
            gridVertices = NativeCore.GridVertices(gridModel, out cells);
            int scalarCount = 0;
            gridScalars = NativeCore.GridScalars(gridModel, out scalarCount);
            gridCells = cells;
            lastGridStats = NativeCore.GridModelStats(gridModel);
            preview.SetGrid(gridVertices, gridScalars, gridCells);
            UpdateGridStatus();
            Log(message + " Ячеек: " + gridCells.ToString("N0") + ".");
        }

        private async void BuildClick(object sender, EventArgs e)
        {
            if (busy) return;
            if (GridMode)
            {
                await BuildGridClick();
                return;
            }
            string deck = deckBox.Text.Trim();
            string property = propertyBox.Text.Trim();
            string keyword = keywordCombo.SelectedItem as string;
            bool allCells = allCellsCheck.Checked;
            if (!File.Exists(deck) ||
                (!allCells && (!File.Exists(property) ||
                               string.IsNullOrEmpty(keyword))))
            {
                LogError("Укажите существующие deck, файл свойства и keyword " +
                         "(или включите «Все активные ячейки»).");
                return;
            }
            if (allCells)
            {
                property = string.Empty;
                keyword = string.Empty;
            }

            var options = ReadOptions();
            cancellation?.Dispose();
            cancellation = new CancellationTokenSource();
            var token = cancellation.Token;
            double lastFraction = -0.01;
            string lastStage = string.Empty;
            NativeCore.ProgressCallback onProgress = (fraction, stage, _) =>
            {
                if (token.IsCancellationRequested) return 0;
                if (fraction - lastFraction < 0.01 && stage == lastStage) return 1;
                lastFraction = fraction;
                lastStage = stage;
                string label = StageLabel(stage);
                int percent = (int)(Math.Max(0.0, Math.Min(1.0, fraction)) * 100);
                PostToUi(() =>
                {
                    progressBar.Value = percent;
                    stageLabel.Text = label;
                });
                return 1;
            };

            SetBusy(true);
            cancelButton.Enabled = true;
            progressBar.Value = 0;
            stageLabel.Text = "Подготовка...";
            Log("Строим печатную модель...");
            try
            {
                if (model == IntPtr.Zero) model = NativeCore.CreateModel();
                await Task.Run(() => NativeCore.LoadModel(model, deck, property, keyword,
                                                         options, onProgress));
                RefreshModel("Готово.");
            }
            catch (NativeCore.BuildCancelledException)
            {
                progressBar.Value = 0;
                Log("Отменено.");
            }
            catch (Exception ex)
            {
                progressBar.Value = 0;
                LogError("Ошибка: " + ex.Message);
            }
            finally
            {
                cancelButton.Enabled = false;
                stageLabel.Text = "";
                SetBusy(false);
            }
        }

        private void CancelClick(object sender, EventArgs e)
        {
            cancellation?.Cancel();
            Log("Отмена запрошена...");
        }

        private async Task RunGridOp(Func<IntPtr, bool> operation, string caption, string done)
        {
            if (!hasGrid || busy) return;
            SetBusy(true);
            Log(caption + "...");
            try
            {
                await Task.Run(() =>
                {
                    if (!operation(gridModel))
                        throw new InvalidOperationException(NativeCore.LastError());
                });
                RefreshGrid(done);
            }
            catch (Exception ex)
            {
                LogError("Ошибка: " + ex.Message);
            }
            finally
            {
                SetBusy(false);
            }
        }

        private async Task RunModelOp(Func<bool> operation, string caption, string done)
        {
            if (!hasModel || busy) return;
            SetBusy(true);
            Log(caption + "...");
            try
            {
                double[] built = null;
                NativeCore.Stats stats = default(NativeCore.Stats);
                int triangles = 0;
                await Task.Run(() =>
                {
                    if (!operation())
                        throw new InvalidOperationException(NativeCore.LastError());
                    built = NativeCore.ModelMesh(model, out triangles);
                    stats = NativeCore.ModelStats(model);
                });
                ApplyModel(built, stats, triangles);
                Log(done);
            }
            catch (Exception ex)
            {
                LogError("Ошибка: " + ex.Message);
            }
            finally
            {
                SetBusy(false);
            }
        }

        private async Task RunEdit(int op, double a, double b, double c, double d,
                                   string caption)
        {
            if (GridMode && hasGrid)
            {
                await RunGridEdit(op, a, b, c, d, caption);
                return;
            }
            if (!hasModel || busy) return;
            SetBusy(true);
            Log(caption + "...");
            try
            {
                double[] built = null;
                NativeCore.Stats stats = default(NativeCore.Stats);
                int triangles = 0;
                await Task.Run(() =>
                {
                    if (!NativeCore.Edit(model, op, a, b, c, d))
                        throw new InvalidOperationException(NativeCore.LastError());
                    built = NativeCore.ModelMesh(model, out triangles);
                    stats = NativeCore.ModelStats(model);
                });
                ApplyModel(built, stats, triangles);
                Log("Готово: " + triangles.ToString("N0") + " треугольников.");
            }
            catch (Exception ex)
            {
                LogError("Ошибка: " + ex.Message);
            }
            finally
            {
                SetBusy(false);
            }
        }

        private async Task RunGridEdit(int op, double a, double b, double c, double d,
                                       string caption)
        {
            if (!hasGrid || busy) return;
            if (op == NativeCore.EditSmooth)
            {
                LogError("Сглаживание доступно только для печатной модели.");
                return;
            }
            SetBusy(true);
            Log(caption + "...");
            try
            {
                await Task.Run(() =>
                {
                    if (!NativeCore.GridEdit(gridModel, op, a, b, c, d))
                        throw new InvalidOperationException(NativeCore.LastError());
                });
                RefreshGrid("Готово.");
            }
            catch (Exception ex)
            {
                LogError("Ошибка: " + ex.Message);
            }
            finally
            {
                SetBusy(false);
            }
        }

        private void RefreshModel(string message)
        {
            int triangles;
            double[] built = NativeCore.ModelMesh(model, out triangles);
            var stats = NativeCore.ModelStats(model);
            ApplyModel(built, stats, triangles);
            Log(message + " Треугольников: " + triangles.ToString("N0") + ".");
        }

        private void ApplyModel(double[] built, NativeCore.Stats stats, int triangles)
        {
            mesh = built;
            hasModel = mesh != null && mesh.Length >= 9;
            preview.SetMesh(mesh);
            UpdateStatus(stats);
        }

        private void UpdateStatus(NativeCore.Stats? stats)
        {
            if (stats.HasValue)
            {
                lastStats = stats.Value;
                string keyword = string.IsNullOrEmpty(stats.Value.property_keyword)
                    ? (stats.Value.code < 0
                        ? "все активные ячейки"
                        : (keywordCombo.SelectedItem as string ?? "—"))
                    : stats.Value.property_keyword;
                string codeText = stats.Value.code < 0
                    ? "все"
                    : stats.Value.code.ToString();
                statusLabel.Text = string.Format(
                    "Печатное тело\nСвойство: {0} (код: {1})\nКлеток: {2:N0}\n" +
                    "Треугольников: {3:N0}\nТела: {4:N0}\n" +
                    "Габариты: {5:F1} × {6:F1} × {7:F1} мм\n" +
                    "Объём: {8:F1} мм³\nWatertight: {9}",
                    keyword, codeText, stats.Value.selected_cells,
                    stats.Value.triangle_count, stats.Value.bodies,
                    stats.Value.size_x, stats.Value.size_y, stats.Value.size_z,
                    stats.Value.volume,
                    stats.Value.watertight != 0 ? "да" : "нет");
                editorStatus.Text = string.Format(
                    "Редактор: печать, {0:N0} треугольников\nГабариты: {1:F1} × {2:F1} × {3:F1} мм",
                    stats.Value.triangle_count, stats.Value.size_x,
                    stats.Value.size_y, stats.Value.size_z);
            }
            UpdateEditorButtons();
        }

        private void UpdateEditorButtons()
        {
            bool ready = (GridMode ? hasGrid : hasModel) && !busy;
            int canUndo = GridMode ? lastGridStats.can_undo : lastStats.can_undo;
            int canRedo = GridMode ? lastGridStats.can_redo : lastStats.can_redo;
            undoButton.Enabled = ready && canUndo != 0;
            redoButton.Enabled = ready && canRedo != 0;
            resetButton.Enabled = ready;
            UpdateSaveButton();
        }

        private void UpdateSaveButton()
        {
            saveButton.Enabled = (GridMode ? hasGrid : hasModel) && !busy;
        }

        private void SetBusy(bool value)
        {
            busy = value;
            UseWaitCursor = value;
            UpdateBuildButton();
            UpdateEditorButtons();
        }

        private async void SaveMeshClick(object sender, EventArgs e)
        {
            if (busy) return;
            if (GridMode && !hasGrid) return;
            if (!GridMode && !hasModel) return;

            int index = formatCombo.SelectedIndex;
            bool grid = GridMode;
            int format;
            string extension;
            if (grid)
            {
                switch (index)
                {
                    case 1: format = NativeCore.FormatGridObj; extension = ".obj"; break;
                    case 2: format = NativeCore.FormatGridPly; extension = ".ply"; break;
                    case 3: format = NativeCore.FormatVtk; extension = ".vtk"; break;
                    case 4: format = NativeCore.FormatVtu; extension = ".vtu"; break;
                    default: format = NativeCore.FormatStl; extension = ".stl"; break;
                }
            }
            else
            {
                format = index == 1 ? NativeCore.FormatObj
                    : index == 2 ? NativeCore.FormatPly : NativeCore.FormatStl;
                extension = format == NativeCore.FormatObj ? ".obj"
                    : format == NativeCore.FormatPly ? ".ply" : ".stl";
            }
            using (var dialog = new SaveFileDialog())
            {
                dialog.Filter = extension == ".obj" ? "OBJ (*.obj)|*.obj"
                    : extension == ".ply" ? "PLY (*.ply)|*.ply"
                    : extension == ".vtk" ? "VTK (*.vtk)|*.vtk"
                    : extension == ".vtu" ? "VTU (*.vtu)|*.vtu"
                    : "STL (*.stl)|*.stl";
                dialog.FileName = (grid ? "grdecl_grid" : "grdecl_print") + extension;
                dialog.AddExtension = true;
                if (dialog.ShowDialog(this) != DialogResult.OK) return;

                SetBusy(true);
                try
                {
                    string path = dialog.FileName;
                    await Task.Run(() =>
                    {
                        if (grid) NativeCore.ExportGrid(gridModel, path, format);
                        else NativeCore.ExportModel(model, path, format);
                    });
                    Log("Сохранено: " + path);
                }
                catch (Exception ex)
                {
                    LogError("Ошибка записи: " + ex.Message);
                }
                finally
                {
                    SetBusy(false);
                }
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                cancellation?.Cancel();
                cancellation?.Dispose();
                NativeCore.DestroyModel(model);
                model = IntPtr.Zero;
                NativeCore.DestroyGridModel(gridModel);
                gridModel = IntPtr.Zero;
            }
            base.Dispose(disposing);
        }
    }
}
