#pragma once
#include <QMainWindow>
#include <QString>
#include <QButtonGroup>
#include <QStackedWidget>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkAxesActor.h>
#include <vtkOrientationMarkerWidget.h>
#include <QVTKOpenGLNativeWidget.h>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QTabWidget>
#include <QPushButton>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "editor/mesh_editor.hpp"
#include "print/print_pipeline.hpp"

// Результаты фоновых операций. Исключения ловятся в рабочем потоке, чтобы
// QFuture никогда не бросал их в главном потоке.
struct PrintBuildOutcome {
    grdecl_print::PrintResult result;
    int code = 0;
    bool cancelled = false;
    std::string error;
};

struct CodeListOutcome {
    std::vector<grdecl_print::PropertyCode> codes;
    bool cancelled = false;
    std::string error;
};

// Главное окно: загрузка модели и параметров, настройка масштаба, просмотр и экспорт.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Открывает .GRDECL, переданный аргументом командной строки/ассоциацией.
    // print_mode=true переключает вкладку «Печать» и готовит deck без сборки.
    void open_deck_path(const QString& path, bool print_mode = false);

protected:
    // Ориентационный виджет создаётся после первого показа: ему нужен
    // инициализированный интерактор окна рендера.
    void showEvent(QShowEvent* event) override;

private slots:
    // Действия, вызываемые кнопками интерфейса или изменением масштаба.
    void open_import_dialog();
    void open_file_dialog();
    void open_print_dialog();
    void build_print_model();
    void refresh_print_codes();
    void print_all_cells_toggled(bool all_cells);
    void print_build_finished();
    void codes_finished();
    void apply_import_mode();
    void refresh_3d_view();
    void open_parameters_dialog();
    void export_print_stl();
    //экспорт кнопки
    void export_obj(); 
    void export_stl();
    void export_ply();
    void export_vtk();
    void export_vtu();
    // Редактор работает и с обычной сеткой, и с печатным мешем.
    void editor_undo();
    void editor_redo();
    void editor_reset();
    void editor_translate();
    void editor_rotate();
    void editor_place_on_table();
    void editor_center_xy();
    void editor_clip();
    void editor_keep_largest();
    void editor_remove_small();
    void editor_smooth();

private:
    void setup_ui();
    void setup_orientation_marker();
    void show_welcome_box();
    void show_option(int index);
    void show_home();
    void load_grid_deck(const QString& file_path);
    void prepare_print_deck(const QString& deck_path);
    void render_grid_state(const grdecl_editor::GridState& state,
                           size_t shown_cells);
    void render_print_state(const grdecl_editor::PrintState& state);
    void render_editor_state();
    void refresh_status_after_edit();
    void apply_print_result(const grdecl_print::PrintResult& result, int code);
    void fill_print_codes_ui(const std::vector<grdecl_print::PropertyCode>& codes);
    void start_codes_load();
    void update_pending_status(const QString& hint);
    QProgressDialog* make_progress_dialog(const QString& title);
    void cleanup_progress();
    void cancel_pending_operation();
    void report_progress(const QString& stage, double fraction);
    // Вершины только видимых ячеек: экспорт должен учитывать правки редактора.
    std::vector<float> visible_grid_vertices() const;
    bool has_fluids = false; // Показывает, загружены ли значения для раскраски ячеек.
    std::vector<int> current_dims; // Размеры сетки по осям X, Y и Z.
    std::vector<float> current_coords; // Координаты концов пилларов из COORD.
    std::vector<float> current_zcorn; // Глубины углов ячеек из ZCORN.
    std::vector<float> current_actnum; // Признак активности каждой ячейки из ACTNUM.
    std::vector<float> current_fluids; // Значения свойства, используемые для раскраски.
    bool has_print_mesh = false; // Сейчас в сцене печатное тело, а не сетка ячеек.
    std::vector<double> print_vertices; // Треугольники печатного тела, 9 чисел на грань.

    // Подготовленный, но ещё не построенный импорт для печати.
    std::string pending_deck;
    std::string pending_property;
    std::string pending_keyword = "FLUIDS";

    QComboBox* importModeCombo;
    QTabWidget* sidebarTabs;
    QStackedWidget* contentStack = nullptr;
    QWidget* navPanel = nullptr;
    QWidget* homePage = nullptr;
    QWidget* workspace = nullptr;
    QWidget* pageHeader = nullptr;
    QLabel* pageTitle = nullptr;
    QPushButton* backButton = nullptr;
    QButtonGroup* navGroup = nullptr;
    QPushButton* btnLoadParams;
    QPushButton* btnBuildPrint;
    QComboBox* printKeywordCombo;
    QComboBox* printCodeCombo;
    QCheckBox* printAllCells;
    QDoubleSpinBox* printSizeSpin;
    QDoubleSpinBox* printPitchSpin;
    QDoubleSpinBox* printLayerPitchSpin;
    QDoubleSpinBox* printVerticalSpin;
    QCheckBox* printLargestOnly;
    bool layer_pitch_user_set = false;

    // Асинхронные операции: диалог прогресса, watcher и флаг отмены.
    QProgressDialog* progressDialog = nullptr;
    QFutureWatcher<PrintBuildOutcome>* printBuildWatcher = nullptr;
    QFutureWatcher<CodeListOutcome>* codeWatcher = nullptr;
    std::shared_ptr<std::atomic<bool>> operationCancel;
    int pending_code = 5;

    QLabel* zScaleLabel;
    QLabel* filterLabel;
    QPushButton* btnExportStl;
    QPushButton* btnExportPrintStl;
    QPushButton* btnExportVtk;
    QPushButton* btnExportVtu;
    QComboBox* filterCombo;
    grdecl_editor::MeshEditor editor; // Редактируемое состояние текущей модели.
    QDoubleSpinBox* editShiftSpin;
    QDoubleSpinBox* editClipSpin;
    QSpinBox* editMinPartSpin;
    QSpinBox* editSmoothIterSpin;
    QDoubleSpinBox* editSmoothStrengthSpin;
    QLabel* editStatusLabel;

    // Виджеты и компоненты VTK, которые обновляются при перестроении сцены.
    QVTKOpenGLNativeWidget* vtkWidget;
    vtkSmartPointer<vtkRenderer> renderer;
    // Триада осей в углу вьюпорта: показывает направление X/Y/Z.
    vtkSmartPointer<vtkAxesActor> axesActor;
    vtkSmartPointer<vtkOrientationMarkerWidget> axesWidget;
    bool orientation_ready = false;
    QCheckBox* showAxesCheck;
    QDoubleSpinBox* zScaleSpin;
    QLabel* statusLabel;
};