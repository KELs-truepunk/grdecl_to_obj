#include "main_window.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QInputDialog>
#include <QMessageBox>
#include <QGroupBox>
#include <QAbstractItemView>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QShortcut>
#include <QSize>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <atomic>
#include <exception>
#include <iostream>
#include <memory>

#include "parser/deck_validation.hpp"
#include "parser/parser.hpp"
#include "grid_builder/grid_builder.hpp"

#include "obj_exporter/obj_exporter.hpp" 
#include "stl_exporter/stl_exporter.hpp"
#include "ply_exporter/ply_exporter.hpp"
#include "vtk_exporter/vtk_exporter.hpp"
#include "vtu_exporter/vtu_exporter.hpp"
#include "print/print_pipeline.hpp"
#include "print/marching_tetrahedra.hpp"
#include "print/stl_writer.hpp"
#include "print/mesh_exporters.hpp"

// Компоненты VTK отвечают за построение и отображение трёхмерной сетки.
#include <vtkProperty.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkCubeSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkUnstructuredGrid.h>
#include <vtkPoints.h>
#include <vtkHexahedron.h>
#include <vtkCellArray.h>
#include <vtkDataSetMapper.h>
#include <vtkFloatArray.h>               
#include <vtkColorTransferFunction.h>    
#include <vtkCellData.h>
#include <vtkPolyData.h>
#include <vtkTriangle.h>

namespace {

QString stage_label(const char* stage) {
    if (stage == nullptr) return QString();
    const std::string name(stage);
    if (name == "load") return QString::fromUtf8("Чтение deck...");
    if (name == "load property") return QString::fromUtf8("Чтение свойства...");
    if (name.rfind("parse", 0) == 0) return QString::fromUtf8("Разбор данных...");
    if (name == "select") return QString::fromUtf8("Выбор ячеек...");
    if (name == "rasterize") return QString::fromUtf8("Дискретизация...");
    if (name == "components") return QString::fromUtf8("Поиск связных тел...");
    if (name == "polygonize") return QString::fromUtf8("Построение поверхности...");
    return QString::fromStdString(name);
}

// Список выпадающего поля живёт в отдельном popup-окне. Его фон оформляется
// правилом QMenu в style.qss (иначе остаются чёрные полосы), системную тень
// отключаем, а строки делаем высокими, чтобы по ним можно было попадать пальцем.
class ComboItemDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(std::max(size.height(), 44));
        return size;
    }
};

void prepare_combo_popup(QComboBox* combo) {
    if (combo == nullptr || combo->view() == nullptr) return;
    combo->setItemDelegate(new ComboItemDelegate(combo));
    QWidget* popup = combo->view()->window();
    if (popup != nullptr && popup != combo) {
        // Тень popup-окна на части платформ рисуется чёрной.
        popup->setWindowFlag(Qt::NoDropShadowWindowHint, true);
        popup->setAttribute(Qt::WA_TranslucentBackground, false);
    }
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("GRDECL Viewer");
    resize(1600, 900);
    setMinimumSize(1024, 600);
    setup_ui();
    show_welcome_box();
}

MainWindow::~MainWindow() {
    if (operationCancel) operationCancel->store(true);
    if (printBuildWatcher) printBuildWatcher->waitForFinished();
    if (codeWatcher) codeWatcher->waitForFinished();
}

QProgressDialog* MainWindow::make_progress_dialog(const QString& title) {
    if (progressDialog) cleanup_progress();
    progressDialog = new QProgressDialog(title, "Отмена", 0, 100, this);
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setMinimumDuration(0);
    progressDialog->setValue(0);
    operationCancel = std::make_shared<std::atomic<bool>>(false);
    QObject::connect(progressDialog, &QProgressDialog::canceled,
                     this, [this]() {
        if (operationCancel) operationCancel->store(true);
    });
    return progressDialog;
}

void MainWindow::cleanup_progress() {
    if (progressDialog) {
        progressDialog->disconnect();
        progressDialog->close();
        progressDialog->deleteLater();
        progressDialog = nullptr;
    }
    operationCancel.reset();
}

void MainWindow::cancel_pending_operation() {
    if (operationCancel) operationCancel->store(true);
    if (printBuildWatcher) {
        printBuildWatcher->waitForFinished();
        printBuildWatcher->deleteLater();
        printBuildWatcher = nullptr;
    }
    if (codeWatcher) {
        codeWatcher->waitForFinished();
        codeWatcher->deleteLater();
        codeWatcher = nullptr;
    }
    cleanup_progress();
    btnBuildPrint->setEnabled(true);
}

void MainWindow::report_progress(const QString& stage, double fraction) {
    if (!progressDialog) return;
    progressDialog->setLabelText(stage);
    progressDialog->setValue(std::max(0, std::min(100,
        static_cast<int>(fraction * 100.0))));
}

void MainWindow::setup_ui() {
    // Макет 1600x900: слева синее меню, справа — приветствие или рабочая зона.
    QWidget* centralWidget = new QWidget(this);
    centralWidget->setObjectName("central");
    QHBoxLayout* mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(24, 24, 24, 24);
    mainLayout->setSpacing(20);

    navPanel = new QWidget(centralWidget);
    navPanel->setObjectName("navPanel");
    navPanel->setFixedWidth(360);
    QVBoxLayout* navLayout = new QVBoxLayout(navPanel);
    navLayout->setContentsMargins(20, 20, 20, 20);
    navLayout->setSpacing(20);

    navGroup = new QButtonGroup(this);
    navGroup->setExclusive(true);
    const QStringList navNames{"Данные", "Печать", "Редактор", "Экспорт"};
    for (int i = 0; i < navNames.size(); ++i) {
        QPushButton* button = new QPushButton(navNames[i], navPanel);
        button->setObjectName("navButton");
        button->setFixedSize(320, 100);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        navGroup->addButton(button, i);
        connect(button, &QPushButton::clicked,
                this, [this, i]() { show_option(i); });
        navLayout->addWidget(button, 0, Qt::AlignHCenter);
    }
    navLayout->addStretch(1);

    QPushButton* exitButton = new QPushButton("ВЫЙТИ", navPanel);
    exitButton->setObjectName("exitButton");
    exitButton->setFixedSize(320, 100);
    exitButton->setCursor(Qt::PointingHandCursor);
    connect(exitButton, &QPushButton::clicked, this, &QWidget::close);
    navLayout->addWidget(exitButton, 0, Qt::AlignHCenter);

    contentStack = new QStackedWidget(centralWidget);
    homePage = new QWidget(contentStack);
    homePage->setObjectName("homePage");
    QVBoxLayout* homeLayout = new QVBoxLayout(homePage);
    homeLayout->setAlignment(Qt::AlignCenter);
    homeLayout->setSpacing(10);
    QLabel* homeTitle = new QLabel("GRDECL", homePage);
    homeTitle->setObjectName("homeTitle");
    homeTitle->setAlignment(Qt::AlignCenter);
    QLabel* homeHint = new QLabel("Выберите раздел слева", homePage);
    homeHint->setObjectName("homeHint");
    homeHint->setAlignment(Qt::AlignCenter);
    homeLayout->addWidget(homeTitle);
    homeLayout->addWidget(homeHint);
    contentStack->addWidget(homePage);

    QFrame* controlPanel = new QFrame(centralWidget);
    controlPanel->setObjectName("controlPanel");
    controlPanel->setFixedWidth(400);
    QVBoxLayout* controlLayout = new QVBoxLayout(controlPanel);
    controlLayout->setContentsMargins(12, 12, 12, 12);
    controlLayout->setSpacing(8);

    sidebarTabs = new QTabWidget(controlPanel);
    sidebarTabs->setObjectName("controlTabs");
    sidebarTabs->setDocumentMode(true);
    sidebarTabs->tabBar()->hide();
    controlLayout->addWidget(sidebarTabs, 1);

    // Каждая страница прокручивается: окно 1600x900 не должно расти из-за
    // высокого содержимого «Редактора» или «Печати».
    auto wrap_page = [](QWidget* page) -> QScrollArea* {
        QScrollArea* area = new QScrollArea;
        area->setObjectName("pageScroll");
        area->setFrameShape(QFrame::NoFrame);
        area->setWidgetResizable(true);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->viewport()->setAutoFillBackground(false);
        area->setWidget(page);
        return area;
    };

    // --- Вкладка «Данные» -------------------------------------------------
    QWidget* dataPage = new QWidget(sidebarTabs);
    dataPage->setObjectName("tabPage");
    QVBoxLayout* dataLayout = new QVBoxLayout(dataPage);

    // Одна кнопка импорта: режим выбирается рядом, чтобы не дублировать открытие файла.
    dataLayout->addWidget(new QLabel("Режим импорта:", dataPage));
    importModeCombo = new QComboBox(dataPage);
    importModeCombo->addItem("Обычная сетка");
    importModeCombo->addItem("Модель для печати");
    connect(importModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::apply_import_mode);
    dataLayout->addWidget(importModeCombo);

    QPushButton* btnLoad = new QPushButton("Открыть .GRDECL", dataPage);
    connect(btnLoad, &QPushButton::clicked, this, &MainWindow::open_import_dialog);
    dataLayout->addWidget(btnLoad);

    btnLoadParams = new QPushButton("Загрузить параметры (FLUIDS)", dataPage);
    connect(btnLoadParams, &QPushButton::clicked, this, &MainWindow::open_parameters_dialog);
    dataLayout->addWidget(btnLoadParams);

    zScaleLabel = new QLabel("Z-Scale:", dataPage);
    dataLayout->addWidget(zScaleLabel);
    zScaleSpin = new QDoubleSpinBox(dataPage);
    zScaleSpin->setRange(1.0, 50.0);
    zScaleSpin->setSingleStep(1.0);
    zScaleSpin->setValue(1.0);
    connect(zScaleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &MainWindow::refresh_3d_view);
    dataLayout->addWidget(zScaleSpin);

    filterLabel = new QLabel("Фильтр (только газ/нефть):", dataPage);
    dataLayout->addWidget(filterLabel);
    filterCombo = new QComboBox(dataPage);
    filterCombo->addItem("Показать всё (вода + газ)");
    filterCombo->addItem("Только коллектор (FLUIDS=5)");
    connect(filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::refresh_3d_view);
    dataLayout->addWidget(filterCombo);

    // Триада осей помогает не потеряться в ориентации модели.
    showAxesCheck = new QCheckBox("Показывать оси XYZ", dataPage);
    showAxesCheck->setChecked(true);
    connect(showAxesCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (orientation_ready && axesWidget) {
            axesWidget->SetEnabled(checked ? 1 : 0);
            vtkWidget->renderWindow()->Render();
        }
    });
    dataLayout->addWidget(showAxesCheck);
    dataLayout->addStretch();
    sidebarTabs->addTab(wrap_page(dataPage), "Данные");

    // --- Вкладка «Печать» -------------------------------------------------
    QWidget* printPage = new QWidget(sidebarTabs);
    printPage->setObjectName("tabPage");
    QVBoxLayout* printLayout = new QVBoxLayout(printPage);

    printLayout->addWidget(new QLabel("Свойство", printPage));
    printKeywordCombo = new QComboBox(printPage);
    connect(printKeywordCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::refresh_print_codes);
    printLayout->addWidget(printKeywordCombo);

    printLayout->addWidget(new QLabel("Код (активных ячеек)", printPage));
    printCodeCombo = new QComboBox(printPage);
    printLayout->addWidget(printCodeCombo);

    printAllCells = new QCheckBox("Все активные ячейки (ACTNUM)", printPage);
    connect(printAllCells, &QCheckBox::toggled,
            this, &MainWindow::print_all_cells_toggled);
    printLayout->addWidget(printAllCells);

    btnBuildPrint = new QPushButton("Построить печатную модель", printPage);
    connect(btnBuildPrint, &QPushButton::clicked, this, &MainWindow::build_print_model);
    printLayout->addWidget(btnBuildPrint);

    printLayout->addWidget(new QLabel("Размер, мм", printPage));
    printSizeSpin = new QDoubleSpinBox(printPage);
    printSizeSpin->setRange(10.0, 500.0);
    printSizeSpin->setValue(140.0);
    printSizeSpin->setSuffix(" мм");
    printLayout->addWidget(printSizeSpin);

    printLayout->addWidget(new QLabel("Шаг по XY, мм", printPage));
    printPitchSpin = new QDoubleSpinBox(printPage);
    printPitchSpin->setRange(0.1, 10.0);
    printPitchSpin->setSingleStep(0.05);
    printPitchSpin->setDecimals(2);
    printPitchSpin->setValue(0.25);
    connect(printPitchSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
                if (!layer_pitch_user_set) {
                    const QSignalBlocker block(printLayerPitchSpin);
                    printLayerPitchSpin->setValue(value);
                }
            });
    printLayout->addWidget(printPitchSpin);

    printLayout->addWidget(new QLabel("Шаг по Z, мм", printPage));
    printLayerPitchSpin = new QDoubleSpinBox(printPage);
    printLayerPitchSpin->setRange(0.1, 10.0);
    printLayerPitchSpin->setSingleStep(0.05);
    printLayerPitchSpin->setDecimals(2);
    printLayerPitchSpin->setValue(0.25);
    connect(printLayerPitchSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { layer_pitch_user_set = true; });
    printLayout->addWidget(printLayerPitchSpin);

    printLayout->addWidget(new QLabel("Вертикальный масштаб", printPage));
    printVerticalSpin = new QDoubleSpinBox(printPage);
    printVerticalSpin->setRange(0.01, 20.0);
    printVerticalSpin->setSingleStep(0.1);
    printVerticalSpin->setValue(1.0);
    printLayout->addWidget(printVerticalSpin);

    printLargestOnly = new QCheckBox("Только самое большое тело", printPage);
    printLargestOnly->setChecked(true);
    printLayout->addWidget(printLargestOnly);

    QLabel* printHint = new QLabel(
        "Шаг Z = 0 означает «как шаг XY». Печать строится из выбранного кода свойства.",
        printPage);
    printHint->setWordWrap(true);
    printLayout->addWidget(printHint);
    printLayout->addStretch();
    sidebarTabs->addTab(wrap_page(printPage), "Печать");

    // --- Вкладка «Редактор» ----------------------------------------------
    // Редактор доступен и для обычной сетки, и для печатного тела.
    QWidget* editorPage = new QWidget(sidebarTabs);
    editorPage->setObjectName("tabPage");
    QVBoxLayout* editLayout = new QVBoxLayout(editorPage);

    QWidget* undoRow = new QWidget(editorPage);
    QHBoxLayout* undoRowLayout = new QHBoxLayout(undoRow);
    undoRowLayout->setContentsMargins(0, 0, 0, 0);
    undoRowLayout->setSpacing(8);
    QPushButton* btnUndo = new QPushButton("Undo", undoRow);
    QPushButton* btnRedo = new QPushButton("Redo", undoRow);
    QPushButton* btnReset = new QPushButton("Сброс", undoRow);
    connect(btnUndo, &QPushButton::clicked, this, &MainWindow::editor_undo);
    connect(btnRedo, &QPushButton::clicked, this, &MainWindow::editor_redo);
    connect(btnReset, &QPushButton::clicked, this, &MainWindow::editor_reset);
    undoRowLayout->addWidget(btnUndo);
    undoRowLayout->addWidget(btnRedo);
    undoRowLayout->addWidget(btnReset);
    editLayout->addWidget(undoRow);

    editLayout->addWidget(new QLabel("Сдвиг по Z (ед. модели / мм):", editorPage));
    editShiftSpin = new QDoubleSpinBox(editorPage);
    editShiftSpin->setRange(-1e6, 1e6);
    editShiftSpin->setDecimals(2);
    editLayout->addWidget(editShiftSpin);
    QPushButton* btnShift = new QPushButton("Применить сдвиг", editorPage);
    connect(btnShift, &QPushButton::clicked, this, &MainWindow::editor_translate);
    editLayout->addWidget(btnShift);

    QPushButton* btnRotate = new QPushButton("Повернуть 90° вокруг Z", editorPage);
    connect(btnRotate, &QPushButton::clicked, this, &MainWindow::editor_rotate);
    editLayout->addWidget(btnRotate);

    QWidget* placeRow = new QWidget(editorPage);
    QHBoxLayout* placeRowLayout = new QHBoxLayout(placeRow);
    placeRowLayout->setContentsMargins(0, 0, 0, 0);
    placeRowLayout->setSpacing(8);
    QPushButton* btnTable = new QPushButton("На стол", placeRow);
    QPushButton* btnCenter = new QPushButton("Центр XY", placeRow);
    connect(btnTable, &QPushButton::clicked, this, &MainWindow::editor_place_on_table);
    connect(btnCenter, &QPushButton::clicked, this, &MainWindow::editor_center_xy);
    placeRowLayout->addWidget(btnTable);
    placeRowLayout->addWidget(btnCenter);
    editLayout->addWidget(placeRow);

    editLayout->addWidget(new QLabel("Отсечь полупространство Z <=:", editorPage));
    editClipSpin = new QDoubleSpinBox(editorPage);
    editClipSpin->setRange(-1e6, 1e6);
    editClipSpin->setDecimals(2);
    editLayout->addWidget(editClipSpin);
    QPushButton* btnClip = new QPushButton("Отсечь", editorPage);
    connect(btnClip, &QPushButton::clicked, this, &MainWindow::editor_clip);
    editLayout->addWidget(btnClip);

    QPushButton* btnLargest = new QPushButton("Оставить largest тело", editorPage);
    connect(btnLargest, &QPushButton::clicked, this, &MainWindow::editor_keep_largest);
    editLayout->addWidget(btnLargest);

    editLayout->addWidget(new QLabel("Удалить тела меньше (ячеек/треуг.):", editorPage));
    editMinPartSpin = new QSpinBox(editorPage);
    editMinPartSpin->setRange(1, 100000000);
    editMinPartSpin->setValue(100);
    editLayout->addWidget(editMinPartSpin);
    QPushButton* btnRemoveSmall = new QPushButton("Удалить мелкие", editorPage);
    connect(btnRemoveSmall, &QPushButton::clicked, this, &MainWindow::editor_remove_small);
    editLayout->addWidget(btnRemoveSmall);

    // Сглаживание доступно только для печатного меша.
    editLayout->addWidget(new QLabel("Сглаживание: итерации / сила", editorPage));
    QWidget* smoothRow = new QWidget(editorPage);
    QHBoxLayout* smoothRowLayout = new QHBoxLayout(smoothRow);
    smoothRowLayout->setContentsMargins(0, 0, 0, 0);
    smoothRowLayout->setSpacing(8);
    editSmoothIterSpin = new QSpinBox(smoothRow);
    editSmoothIterSpin->setRange(1, 20);
    editSmoothIterSpin->setValue(2);
    editSmoothIterSpin->setSuffix(" итер.");
    editSmoothStrengthSpin = new QDoubleSpinBox(smoothRow);
    editSmoothStrengthSpin->setRange(0.05, 1.0);
    editSmoothStrengthSpin->setSingleStep(0.05);
    editSmoothStrengthSpin->setDecimals(2);
    editSmoothStrengthSpin->setValue(0.5);
    smoothRowLayout->addWidget(editSmoothIterSpin);
    smoothRowLayout->addWidget(editSmoothStrengthSpin);
    editLayout->addWidget(smoothRow);
    QPushButton* btnSmooth = new QPushButton("Сгладить поверхность", editorPage);
    connect(btnSmooth, &QPushButton::clicked, this, &MainWindow::editor_smooth);
    editLayout->addWidget(btnSmooth);
    QLabel* smoothHint = new QLabel(
        "Работает для печатной модели: топология и watertight сохраняются.",
        editorPage);
    smoothHint->setWordWrap(true);
    editLayout->addWidget(smoothHint);

    editStatusLabel = new QLabel("Редактор: модель не загружена", editorPage);
    editStatusLabel->setObjectName("editStatusLabel");
    editStatusLabel->setWordWrap(true);
    editLayout->addWidget(editStatusLabel);
    editLayout->addStretch();
    sidebarTabs->addTab(wrap_page(editorPage), "Редактор");

    // --- Вкладка «Экспорт» -----------------------------------------------
    QWidget* exportPage = new QWidget(sidebarTabs);
    exportPage->setObjectName("tabPage");
    QVBoxLayout* exportLayout = new QVBoxLayout(exportPage);

    QPushButton* btnExport = new QPushButton("Экспорт в .OBJ", exportPage);
    connect(btnExport, &QPushButton::clicked, this, &MainWindow::export_obj);
    exportLayout->addWidget(btnExport);

    btnExportStl = new QPushButton("Экспорт в .STL", exportPage);
    connect(btnExportStl, &QPushButton::clicked, this, &MainWindow::export_stl);
    exportLayout->addWidget(btnExportStl);

    QPushButton* btnExportPly = new QPushButton("Экспорт в .PLY", exportPage);
    connect(btnExportPly, &QPushButton::clicked, this, &MainWindow::export_ply);
    exportLayout->addWidget(btnExportPly);

    btnExportVtk = new QPushButton("Экспорт в .VTK", exportPage);
    connect(btnExportVtk, &QPushButton::clicked, this, &MainWindow::export_vtk);
    exportLayout->addWidget(btnExportVtk);

    btnExportVtu = new QPushButton("Экспорт в .VTU", exportPage);
    connect(btnExportVtu, &QPushButton::clicked, this, &MainWindow::export_vtu);
    exportLayout->addWidget(btnExportVtu);

    btnExportPrintStl = new QPushButton("Сохранить STL (печать)", exportPage);
    connect(btnExportPrintStl, &QPushButton::clicked, this, &MainWindow::export_print_stl);
    exportLayout->addWidget(btnExportPrintStl);

    QLabel* exportHint = new QLabel(
        "Экспортируется текущее состояние после правок: сдвиг, поворот, "
        "отсечение и удаление тел.",
        exportPage);
    exportHint->setWordWrap(true);
    exportLayout->addWidget(exportHint);
    exportLayout->addStretch();
    sidebarTabs->addTab(wrap_page(exportPage), "Экспорт");

    // Статус модели виден на любой вкладке рабочей зоны.
    statusLabel = new QLabel("Модель не загружена", controlPanel);
    statusLabel->setObjectName("statusLabel");
    statusLabel->setWordWrap(true);
    controlLayout->addWidget(statusLabel);

    vtkWidget = new QVTKOpenGLNativeWidget(centralWidget);
    vtkWidget->setRenderWindow(vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New());

    renderer = vtkSmartPointer<vtkRenderer>::New();
    vtkWidget->renderWindow()->AddRenderer(renderer);

    // Мягкий градиентный фон помогает лучше различать объёмную сетку.
    renderer->SetBackground(0.1, 0.2, 0.4);
    renderer->SetBackground2(0.8, 0.9, 1.0);
    renderer->GradientBackgroundOn();

    workspace = new QWidget(centralWidget);
    workspace->setObjectName("workspace");
    QVBoxLayout* workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(0, 0, 0, 0);
    workspaceLayout->setSpacing(16);

    // Верхняя строка полноэкранного раздела: крупная кнопка «Назад» и название.
    pageHeader = new QWidget(workspace);
    pageHeader->setObjectName("pageHeader");
    QHBoxLayout* headerLayout = new QHBoxLayout(pageHeader);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(18);

    backButton = new QPushButton("Назад", pageHeader);
    backButton->setObjectName("backButton");
    backButton->setFixedSize(180, 64);
    backButton->setCursor(Qt::PointingHandCursor);
    backButton->setIcon(style()->standardIcon(QStyle::SP_ArrowBack));
    backButton->setIconSize(QSize(24, 24));
    connect(backButton, &QPushButton::clicked, this, &MainWindow::show_home);
    headerLayout->addWidget(backButton);

    pageTitle = new QLabel("Данные", pageHeader);
    pageTitle->setObjectName("pageTitle");
    headerLayout->addWidget(pageTitle);
    headerLayout->addStretch(1);

    QWidget* body = new QWidget(workspace);
    body->setObjectName("pageBody");
    QHBoxLayout* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(20);
    bodyLayout->addWidget(controlPanel);
    bodyLayout->addWidget(vtkWidget, 1);

    workspaceLayout->addWidget(pageHeader);
    workspaceLayout->addWidget(body, 1);

    contentStack->addWidget(workspace);
    contentStack->setCurrentWidget(homePage);

    apply_import_mode();
    // Все выпадающие списки созданы: убираем чёрную рамку popup и увеличиваем
    // строки под касание.
    for (QComboBox* combo : findChildren<QComboBox*>()) {
        prepare_combo_popup(combo);
    }
    mainLayout->addWidget(navPanel);
    mainLayout->addWidget(contentStack, 1);
    setCentralWidget(centralWidget);

    // Esc возвращает на главный экран; выбранная вкладка сохраняется.
    QShortcut* escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, &MainWindow::show_home);

    show_home();
}

void MainWindow::show_option(int index) {
    if (!sidebarTabs || !contentStack || !workspace) return;
    if (index < 0 || index >= sidebarTabs->count()) return;
    sidebarTabs->setCurrentIndex(index);
    if (pageTitle) pageTitle->setText(sidebarTabs->tabText(index));
    contentStack->setCurrentWidget(workspace);
    // Раздел занимает всё окно: стартовая боковая панель полностью убирается.
    if (navPanel) navPanel->setVisible(false);
    if (navGroup) {
        if (QAbstractButton* button = navGroup->button(index)) {
            button->setChecked(true);
        }
    }
}

void MainWindow::show_home() {
    if (!contentStack || !homePage) return;
    if (navPanel) navPanel->setVisible(true);
    contentStack->setCurrentWidget(homePage);
    if (navGroup) {
        navGroup->setExclusive(false);
        for (QAbstractButton* button : navGroup->buttons()) {
            button->setChecked(false);
        }
        navGroup->setExclusive(true);
    }
}

void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
    if (!orientation_ready) setup_orientation_marker();
}

void MainWindow::setup_orientation_marker() {
    if (!vtkWidget || !vtkWidget->renderWindow()) return;
    vtkRenderWindow* window = vtkWidget->renderWindow();
    // Интерактор создаётся QVTKOpenGLNativeWidget вместе с окном рендера.
    if (!window->GetInteractor()) return;

    axesActor = vtkSmartPointer<vtkAxesActor>::New();
    axesActor->SetTotalLength(1.0, 1.0, 1.0);
    axesActor->SetShaftTypeToCylinder();
    axesActor->SetCylinderRadius(0.03);
    axesActor->SetConeRadius(0.15);
    axesActor->SetConeResolution(16);
    // Подписи X/Y/Z включены по умолчанию; размер подобран под угол вьюпорта.
    axesActor->SetNormalizedShaftLength(0.85, 0.85, 0.85);
    axesActor->SetNormalizedTipLength(0.15, 0.15, 0.15);

    axesWidget = vtkSmartPointer<vtkOrientationMarkerWidget>::New();
    axesWidget->SetOrientationMarker(axesActor);
    axesWidget->SetInteractor(window->GetInteractor());
    axesWidget->SetViewport(0.0, 0.0, 0.18, 0.18);
    axesWidget->SetEnabled(1);
    axesWidget->InteractiveOff();

    orientation_ready = true;
    axesWidget->SetEnabled(showAxesCheck->isChecked() ? 1 : 0);
}

void MainWindow::show_welcome_box() {
    // Пока пользователь не загрузил модель, показываем в окне простой куб-пример.
    vtkSmartPointer<vtkCubeSource> cubeSource = vtkSmartPointer<vtkCubeSource>::New();
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(cubeSource->GetOutputPort());
    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    renderer->AddActor(actor);
    renderer->ResetCamera();
}

void MainWindow::open_file_dialog() {
    const QString file_path = QFileDialog::getOpenFileName(
        this, "Открыть модель пласта", "",
        "GRDECL Files (*.GRDECL *.grdecl);;All Files (*)");
    if (file_path.isEmpty()) return;
    load_grid_deck(file_path);
}

void MainWindow::load_grid_deck(const QString& file_path) {
    show_option(0);
    try {
        // Сначала проверяем файл и размеры сетки, затем читаем геометрию и активность ячеек.
        Parser parser(file_path.toStdString());
        if (!parser.load()) {
            QMessageBox::critical(this, "Ошибка", "Не удалось открыть файл.");
            return;
        }

        current_dims = parser.get_specgrid();
        if (current_dims.size() != 3) {
            QMessageBox::warning(this, "Внимание", "SPECGRID не найден или поврежден.");
            return;
        }

        has_print_mesh = false;
        print_vertices.clear();
        current_coords = parser.parse_keyword("COORD");
        current_zcorn = parser.parse_keyword("ZCORN");
        current_actnum = parser.parse_keyword("ACTNUM");

        // Проверяем размеры до вызова GridBuilder: иначе он тихо вернёт пустую сетку.
        const size_t expected_coords = 6ull *
            (static_cast<size_t>(current_dims[0]) + 1) *
            (static_cast<size_t>(current_dims[1]) + 1);
        const size_t expected_zcorn = 8ull *
            static_cast<size_t>(current_dims[0]) *
            static_cast<size_t>(current_dims[1]) *
            static_cast<size_t>(current_dims[2]);
        if (current_coords.size() != expected_coords ||
            current_zcorn.size() != expected_zcorn) {
            QMessageBox::critical(
                this, "Ошибка GRDECL",
                QString("Некорректные размеры COORD/ZCORN:\n"
                        "COORD: %1 (ожидалось %2)\n"
                        "ZCORN: %3 (ожидалось %4)\n"
                        "Проверьте файл и его INCLUDE-секции.")
                    .arg(current_coords.size()).arg(expected_coords)
                    .arg(current_zcorn.size()).arg(expected_zcorn));
            return;
        }

        // Свойства ячеек загружаются отдельно через кнопку «Загрузить параметры».
        refresh_3d_view();
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", QString("Ошибка парсинга: %1").arg(e.what()));
    }
}

void MainWindow::apply_import_mode() {
    const bool printing = importModeCombo->currentIndex() == 1;
    // Режим печати открывает свою вкладку, обычная сетка — вкладку данных.
    if (sidebarTabs) {
        const int page = printing ? 1 : 0;
        sidebarTabs->setCurrentIndex(page);
        if (workspace && contentStack &&
            contentStack->currentWidget() == workspace && pageTitle) {
            pageTitle->setText(sidebarTabs->tabText(page));
        }
    }
    btnLoadParams->setVisible(!printing);
    zScaleLabel->setVisible(!printing);
    zScaleSpin->setVisible(!printing);
    filterLabel->setVisible(!printing);
    filterCombo->setVisible(!printing);
    btnExportStl->setVisible(!printing);
    btnExportVtk->setVisible(!printing);
    btnExportVtu->setVisible(!printing);
    btnExportPrintStl->setVisible(printing);
}

void MainWindow::open_import_dialog() {
    if (importModeCombo->currentIndex() == 1) {
        open_print_dialog();
    } else {
        open_file_dialog();
    }
}

void MainWindow::open_print_dialog() {
    const QString deck_path = QFileDialog::getOpenFileName(
        this, "Импорт GRDECL для 3D-печати", "",
        "GRDECL Files (*.GRDECL *.grdecl);;All Files (*)");
    if (deck_path.isEmpty()) return;
    prepare_print_deck(deck_path);
}

void MainWindow::prepare_print_deck(const QString& deck_path) {
    if (deck_path.isEmpty()) return;
    show_option(1);
    const std::string deck = deck_path.toStdString();
    const bool all_cells = printAllCells->isChecked();
    std::string property;
    try {
        property = grdecl_print::find_property_file(deck, "FLUIDS");
        if (property.empty() && !all_cells) {
            const QString manual = QFileDialog::getOpenFileName(
                this, "Выберите файл со свойством (FLUIDS/SAT_ZONES)", "",
                "GRDECL Files (*.GRDECL *.grdecl);;All Files (*)");
            if (manual.isEmpty()) return;
            property = manual.toStdString();
        }

        if (!property.empty()) {
            auto keywords = grdecl_print::find_property_keywords(property);
            if (keywords.empty() && !all_cells) {
                QMessageBox::warning(this, "Печатная модель",
                                     "В файле свойства не найдены FLUIDS/SAT_ZONES/SATNUM/PORO.");
                return;
            }

            const QSignalBlocker block(printKeywordCombo);
            printKeywordCombo->clear();
            std::string chosen = keywords.empty() ? "FLUIDS" : keywords.front();
            for (const std::string& keyword : keywords) {
                printKeywordCombo->addItem(QString::fromStdString(keyword),
                                           QString::fromStdString(keyword));
                if (keyword == "FLUIDS") chosen = keyword;
            }
            const int chosen_index = printKeywordCombo->findData(
                QString::fromStdString(chosen));
            if (chosen_index >= 0) printKeywordCombo->setCurrentIndex(chosen_index);
        } else {
            const QSignalBlocker block(printKeywordCombo);
            printKeywordCombo->clear();
        }
    } catch (const std::exception& e) {
        if (!all_cells) {
            QMessageBox::critical(this, "Печатная модель",
                                  QString("Ошибка чтения свойства: %1").arg(e.what()));
            return;
        }
    }

    pending_deck = deck;
    pending_property = property;
    pending_code = all_cells ? -1 : 5;
    if (all_cells) {
        pending_keyword.clear();
        printCodeCombo->clear();
        update_pending_status(
            QString::fromUtf8("Все активные ячейки (ACTNUM)."));
    } else {
        pending_keyword = printKeywordCombo->currentData().toString().toStdString();
        if (pending_keyword.empty()) {
            QMessageBox::warning(this, "Печатная модель",
                                 "Не удалось определить keyword свойства.");
            return;
        }
        start_codes_load();
    }
}

void MainWindow::open_deck_path(const QString& path, bool print_mode) {
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        QMessageBox::warning(
            this, "GRDECL",
            QString("Файл не найден:\n%1").arg(path));
        return;
    }
    if (info.suffix().compare("grdecl", Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(
            this, "GRDECL",
            QString("Ожидается файл .GRDECL:\n%1").arg(path));
        return;
    }

    // setCurrentIndex сам вызывает apply_import_mode, но при совпадении
    // индекса сигнала не будет — вызываем явно.
    importModeCombo->setCurrentIndex(print_mode ? 1 : 0);
    apply_import_mode();
    show_option(print_mode ? 1 : 0);
    if (print_mode) {
        prepare_print_deck(info.absoluteFilePath());
    } else {
        load_grid_deck(info.absoluteFilePath());
    }
}

void MainWindow::print_all_cells_toggled(bool all_cells) {
    if (!printCodeCombo || !printKeywordCombo) return;
    printCodeCombo->setEnabled(!all_cells);
    printKeywordCombo->setEnabled(!all_cells);
    if (all_cells) {
        if (codeWatcher) cancel_pending_operation();
        pending_code = -1;
        if (!pending_deck.empty()) {
            update_pending_status(
                QString::fromUtf8("Все активные ячейки (ACTNUM)."));
        }
        return;
    }
    if (pending_deck.empty()) return;
    if (pending_property.empty()) {
        update_pending_status(QString::fromUtf8(
            "Для печати по коду выберите deck заново."));
        return;
    }
    start_codes_load();
}

void MainWindow::update_pending_status(const QString& hint) {
    if (printAllCells && printAllCells->isChecked()) {
        statusLabel->setText(
            QString("Подготовлено для печати:\n%1\nВсе активные ячейки (ACTNUM)\n%2")
                .arg(QString::fromStdString(pending_deck))
                .arg(hint));
        return;
    }
    statusLabel->setText(
        QString("Подготовлено для печати:\n%1\nСвойство: %2 (%3)\n%4")
            .arg(QString::fromStdString(pending_deck))
            .arg(QString::fromStdString(pending_property))
            .arg(QString::fromStdString(pending_keyword))
            .arg(hint));
}

void MainWindow::start_codes_load() {
    if (pending_deck.empty() || pending_property.empty() ||
        pending_keyword.empty()) {
        return;
    }
    if (codeWatcher || printBuildWatcher) cancel_pending_operation();

    make_progress_dialog(QString::fromUtf8("Чтение кодов свойства..."));
    const std::string deck = pending_deck;
    const std::string property = pending_property;
    const std::string keyword = pending_keyword;
    const auto cancel = operationCancel;
    auto callback = [this, cancel](const char* stage, double fraction) {
        if (cancel->load(std::memory_order_relaxed)) return false;
        const QString label = stage_label(stage);
        QMetaObject::invokeMethod(this, [this, label, fraction]() {
            report_progress(label, fraction);
        }, Qt::QueuedConnection);
        return true;
    };

    codeWatcher = new QFutureWatcher<CodeListOutcome>(this);
    connect(codeWatcher, &QFutureWatcher<CodeListOutcome>::finished,
            this, &MainWindow::codes_finished);
    codeWatcher->setFuture(QtConcurrent::run([=]() -> CodeListOutcome {
        CodeListOutcome out;
        try {
            out.codes = grdecl_print::list_property_codes(
                deck, property, keyword, callback);
        } catch (const grdecl_core::Cancelled&) {
            out.cancelled = true;
        } catch (const std::exception& e) {
            out.error = e.what();
        }
        return out;
    }));
    update_pending_status(QString::fromUtf8("Загрузка кодов..."));
}

void MainWindow::fill_print_codes_ui(
    const std::vector<grdecl_print::PropertyCode>& codes) {
    printCodeCombo->clear();
    int code5_index = -1;
    int max_index = 0;
    size_t largest_active = 0;
    for (size_t i = 0; i < codes.size(); ++i) {
        const auto& item = codes[i];
        printCodeCombo->addItem(
            QString("код %1 — %2 активных").arg(item.code).arg(item.active_cells),
            item.code);
        if (item.code == 5) code5_index = static_cast<int>(i);
        if (item.active_cells > largest_active) {
            largest_active = item.active_cells;
            max_index = static_cast<int>(i);
        }
    }
    // Код 5 — эталонный для печати; если его нет, берём самый крупный.
    printCodeCombo->setCurrentIndex(code5_index >= 0 ? code5_index : max_index);
}

void MainWindow::refresh_print_codes() {
    if (pending_deck.empty() || pending_property.empty()) return;
    const std::string keyword =
        printKeywordCombo->currentData().toString().toStdString();
    if (keyword.empty() || keyword == pending_keyword) return;
    pending_keyword = keyword;
    start_codes_load();
}

void MainWindow::codes_finished() {
    if (!codeWatcher) return;
    const CodeListOutcome out = codeWatcher->result();
    codeWatcher->deleteLater();
    codeWatcher = nullptr;
    cleanup_progress();

    if (out.cancelled) {
        update_pending_status(QString::fromUtf8("Загрузка кодов отменена."));
        return;
    }
    if (!out.error.empty()) {
        QMessageBox::warning(this, "Печатная модель",
                             QString("Не удалось прочитать коды: %1")
                                 .arg(QString::fromStdString(out.error)));
        return;
    }
    if (out.codes.empty()) {
        update_pending_status(QString::fromUtf8("В свойстве нет значений ячеек."));
        return;
    }
    fill_print_codes_ui(out.codes);
    pending_code = printCodeCombo->currentData().toInt();
    update_pending_status(
        QString::fromUtf8("Нажмите «Построить печатную модель»."));
}

void MainWindow::build_print_model() {
    const bool all_cells = printAllCells->isChecked();
    if (pending_deck.empty() ||
        (!all_cells && pending_property.empty())) {
        QMessageBox::warning(this, "Печатная модель",
                             "Сначала откройте GRDECL в режиме «Модель для печати».");
        return;
    }
    if (printBuildWatcher) return;
    if (codeWatcher) cancel_pending_operation();

    grdecl_print::PrintOptions options;
    options.all_cells = all_cells;
    options.code = all_cells ? -1 : printCodeCombo->currentData().toInt();
    options.size_mm = printSizeSpin->value();
    options.pitch_mm = printPitchSpin->value();
    options.layer_pitch_mm = printLayerPitchSpin->value();
    options.vertical_scale = printVerticalSpin->value();
    options.largest_body_only = printLargestOnly->isChecked();
    pending_code = options.code;

    const std::string deck = pending_deck;
    const std::string property = all_cells ? std::string() : pending_property;
    const std::string keyword = all_cells ? std::string("FLUIDS") : pending_keyword;
    make_progress_dialog(QString::fromUtf8("Построение печатной модели..."));
    const auto cancel = operationCancel;
    auto callback = [this, cancel](const char* stage, double fraction) {
        if (cancel->load(std::memory_order_relaxed)) return false;
        const QString label = stage_label(stage);
        QMetaObject::invokeMethod(this, [this, label, fraction]() {
            report_progress(label, fraction);
        }, Qt::QueuedConnection);
        return true;
    };
    options.progress = callback;

    btnBuildPrint->setEnabled(false);
    printBuildWatcher = new QFutureWatcher<PrintBuildOutcome>(this);
    connect(printBuildWatcher, &QFutureWatcher<PrintBuildOutcome>::finished,
            this, &MainWindow::print_build_finished);
    printBuildWatcher->setFuture(QtConcurrent::run([=]() -> PrintBuildOutcome {
        PrintBuildOutcome out;
        out.code = options.code;
        try {
            out.result = grdecl_print::build_print_mesh(
                deck, property, keyword, options);
        } catch (const grdecl_core::Cancelled&) {
            out.cancelled = true;
        } catch (const std::exception& e) {
            out.error = e.what();
        }
        return out;
    }));
}

void MainWindow::print_build_finished() {
    if (!printBuildWatcher) return;
    const PrintBuildOutcome out = printBuildWatcher->result();
    printBuildWatcher->deleteLater();
    printBuildWatcher = nullptr;
    cleanup_progress();
    btnBuildPrint->setEnabled(true);

    if (out.cancelled) {
        statusLabel->setText(QString::fromUtf8("Построение отменено."));
        return;
    }
    if (!out.error.empty()) {
        QMessageBox::critical(this, "Печатная модель",
                              QString("Ошибка построения: %1")
                                  .arg(QString::fromStdString(out.error)));
        return;
    }
    if (!out.result.ok) {
        QMessageBox::warning(this, "Печатная модель",
                             QString::fromStdString(out.result.error));
        return;
    }
    apply_print_result(out.result, out.code);
}

void MainWindow::apply_print_result(const grdecl_print::PrintResult& result, int code) {
    has_print_mesh = true;
    print_vertices = result.vertices;
    editor.set_print(grdecl_editor::PrintState{result.vertices});
    render_print_state(editor.print());
    editStatusLabel->setText(QString("Редактор: печать, %1 треугольников")
                                 .arg(result.triangles));

    const grdecl_print::TriangleMesh built{result.vertices};
    const auto validation = grdecl_print::validate_mesh(built);
    double min_x = 0.0, min_y = 0.0, min_z = 0.0;
    double max_x = 0.0, max_y = 0.0, max_z = 0.0;
    for (size_t i = 0; i + 2 < result.vertices.size(); i += 3) {
        min_x = std::min(min_x, result.vertices[i]);
        min_y = std::min(min_y, result.vertices[i + 1]);
        min_z = std::min(min_z, result.vertices[i + 2]);
        max_x = std::max(max_x, result.vertices[i]);
        max_y = std::max(max_y, result.vertices[i + 1]);
        max_z = std::max(max_z, result.vertices[i + 2]);
    }
    const QString propertyText = result.all_cells
        ? QString::fromUtf8("все активные ячейки")
        : QString::fromStdString(result.property_keyword);
    const QString codeText = result.all_cells
        ? QString::fromUtf8("все")
        : QString::number(code);
    statusLabel->setText(
        QString("Печатное тело\nСвойство: %1 (код: %2)\nКлеток: %3\nТреугольников: %4\n"
                "Тела: %5\nГабариты: %6 x %7 x %8 мм\nОбъём: %9 мм³\nWatertight: %10")
            .arg(propertyText)
            .arg(codeText)
            .arg(result.selected_cells)
            .arg(result.triangles)
            .arg(result.bodies)
            .arg(max_x - min_x, 0, 'f', 1)
            .arg(max_y - min_y, 0, 'f', 1)
            .arg(max_z - min_z, 0, 'f', 1)
            .arg(grdecl_print::signed_volume(built), 0, 'f', 1)
            .arg(validation.watertight ? "да" : "нет"));

    QMessageBox::information(this, "Печатная модель",
        QString("Готово: %1 треугольников.\nСохраните STL кнопкой «Сохранить STL (печать)».")
            .arg(result.triangles));
}

void MainWindow::export_print_stl() {
    if (!has_print_mesh || print_vertices.empty()) {
        QMessageBox::warning(this, "Предупреждение",
                             "Сначала импортируйте GRDECL для 3D-печати.");
        return;
    }

    const QString path = QFileDialog::getSaveFileName(
        this, "Сохранить печатное тело в STL", "", "STL (*.stl);;All Files (*)");
    if (path.isEmpty()) return;

    const auto& triangles = editor.kind() == grdecl_editor::MeshEditor::Kind::Print
                                ? editor.print().triangles : print_vertices;
    const grdecl_print::TriangleMesh mesh{triangles};
    if (grdecl_print::write_binary_stl(path.toStdString(), mesh)) {
        QMessageBox::information(this, "Успех", "STL для печати сохранён.");
    } else {
        QMessageBox::critical(this, "Ошибка", "Не удалось записать STL.");
    }
}

void MainWindow::refresh_3d_view() {
    // Печатное тело показывается как треугольная поверхность, его нельзя перерисовать
    // как обычную сетку при изменении Z-Scale или фильтра.
    if (has_print_mesh) return;
    if (current_dims.empty()) return;

    float zVal = zScaleSpin->value();

    // Копируем оригинальный ACTNUM и применяем фильтр коллектора.
    std::vector<float> filtered_actnum = current_actnum;
    if (filterCombo->currentIndex() == 1 && has_fluids && !current_fluids.empty()) {
        for (size_t i = 0; i < filtered_actnum.size(); ++i) {
            if (i < current_fluids.size() && current_fluids[i] != 5.0f) {
                filtered_actnum[i] = 0.0f;
            }
        }
    }

    std::string size_error;
    if (!grdecl_core::validate_deck_sizes(
            current_dims,
            {current_coords.size(), current_zcorn.size(),
             filtered_actnum.size()},
            size_error)) {
        QMessageBox::warning(this, "GRDECL",
                             QString::fromStdString(size_error));
        return;
    }

    auto mesh = GridBuilder::build_mesh_grid(current_dims, current_coords,
                                             current_zcorn, filtered_actnum,
                                             current_fluids, zVal);
    if (mesh.vertices.empty()) {
        QMessageBox::warning(this, "Внимание", "Сетка пуста.");
        return;
    }

    grdecl_editor::GridState state;
    state.dims = current_dims;
    state.vertices = mesh.vertices;
    state.scalars = mesh.scalars;
    const size_t total_cells = static_cast<size_t>(current_dims[0]) *
                               current_dims[1] * current_dims[2];
    state.active.assign(total_cells, 1);
    for (size_t c = 0; c < total_cells; ++c) {
        if (c < filtered_actnum.size() && filtered_actnum[c] < 0.5f) {
            state.active[c] = 0;
        }
    }
    // GridBuilder обходит ячейки в порядке k, j, i — сохраняем это соответствие,
    // чтобы редактор мог работать с полной сеткой, а рендер — с упакованными вершинами.
    for (int k = 0; k < current_dims[2]; ++k) {
        for (int j = 0; j < current_dims[1]; ++j) {
            for (int i = 0; i < current_dims[0]; ++i) {
                const size_t cell = (static_cast<size_t>(k) * current_dims[1] + j) *
                                    current_dims[0] + i;
                if (cell < state.active.size() && state.active[cell] != 0) {
                    state.cell_indices.push_back(cell);
                }
            }
        }
    }

    editor.set_grid(state);
    render_grid_state(editor.grid(), state.cell_indices.size());
    editStatusLabel->setText(QString("Редактор: сетка, %1 ячеек")
                                 .arg(state.cell_indices.size()));
}

void MainWindow::render_grid_state(const grdecl_editor::GridState& state,
                                   size_t shown_cells) {
    // VTK получает плоский список координат и связывает каждые восемь точек в ячейку.
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    points->SetNumberOfPoints(state.vertices.size() / 3);
    for (size_t i = 0; i < state.vertices.size(); i += 3) {
        points->SetPoint(i / 3, state.vertices[i], state.vertices[i + 1],
                         state.vertices[i + 2]);
    }

    vtkSmartPointer<vtkUnstructuredGrid> grid = vtkSmartPointer<vtkUnstructuredGrid>::New();
    grid->SetPoints(points);

    vtkSmartPointer<vtkFloatArray> scalars = vtkSmartPointer<vtkFloatArray>::New();
    scalars->SetName("Fluids");

    const size_t blocks = state.vertices.size() / 24;
    size_t active_blocks = 0;
    for (size_t block = 0; block < blocks; ++block) {
        const size_t cell = block < state.cell_indices.size()
                                ? state.cell_indices[block] : block;
        if (cell < state.active.size() && state.active[cell] == 0) continue;
        ++active_blocks;

        vtkSmartPointer<vtkHexahedron> hex = vtkSmartPointer<vtkHexahedron>::New();
        const size_t base = block * 8;
        for (int v = 0; v < 8; ++v) {
            hex->GetPointIds()->SetId(v, static_cast<vtkIdType>(base + v));
        }
        grid->InsertNextCell(hex->GetCellType(), hex->GetPointIds());
        if (block < state.scalars.size()) scalars->InsertNextValue(state.scalars[block]);
    }
    grid->GetCellData()->SetScalars(scalars);

    vtkSmartPointer<vtkDataSetMapper> mapper = vtkSmartPointer<vtkDataSetMapper>::New();
    mapper->SetInputData(grid);
    if (has_fluids && active_blocks > 0) {
        mapper->ScalarVisibilityOn();
        mapper->SetScalarModeToUseCellData();
        mapper->SetColorModeToMapScalars();
        vtkSmartPointer<vtkColorTransferFunction> lut =
            vtkSmartPointer<vtkColorTransferFunction>::New();
        lut->AddRGBPoint(0.0, 0.8, 0.8, 0.8);
        lut->AddRGBPoint(5.0, 0.9, 0.4, 0.1);
        mapper->SetLookupTable(lut);
    } else {
        mapper->ScalarVisibilityOff();
    }

    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    if (!has_fluids) actor->GetProperty()->SetColor(0.5, 0.8, 1.0);
    actor->GetProperty()->EdgeVisibilityOn();
    actor->GetProperty()->SetEdgeColor(0.2, 0.2, 0.2);
    actor->GetProperty()->SetLineWidth(0.5);

    renderer->RemoveAllViewProps();
    renderer->AddActor(actor);
    renderer->ResetCamera();
    vtkWidget->renderWindow()->Render();

    statusLabel->setText(QString("Grid: %1x%2x%3\nCells: %4\nZ-Scale: %5")
        .arg(state.dims.size() > 0 ? state.dims[0] : 0)
        .arg(state.dims.size() > 1 ? state.dims[1] : 0)
        .arg(state.dims.size() > 2 ? state.dims[2] : 0)
        .arg(shown_cells).arg(zScaleSpin->value()));
}

void MainWindow::render_print_state(const grdecl_editor::PrintState& state) {
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> triangles = vtkSmartPointer<vtkCellArray>::New();
    for (size_t i = 0; i + 8 < state.triangles.size(); i += 9) {
        const vtkIdType ids[3] = {
            points->InsertNextPoint(state.triangles[i + 0], state.triangles[i + 1],
                                    state.triangles[i + 2]),
            points->InsertNextPoint(state.triangles[i + 3], state.triangles[i + 4],
                                    state.triangles[i + 5]),
            points->InsertNextPoint(state.triangles[i + 6], state.triangles[i + 7],
                                    state.triangles[i + 8])
        };
        triangles->InsertNextCell(3, ids);
    }

    vtkSmartPointer<vtkPolyData> surface = vtkSmartPointer<vtkPolyData>::New();
    surface->SetPoints(points);
    surface->SetPolys(triangles);
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(surface);
    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(0.95, 0.65, 0.2);

    renderer->RemoveAllViewProps();
    renderer->AddActor(actor);
    renderer->ResetCamera();
    vtkWidget->renderWindow()->Render();
}

void MainWindow::render_editor_state() {
    if (editor.kind() == grdecl_editor::MeshEditor::Kind::Grid) {
        size_t shown = 0;
        const auto& state = editor.grid();
        for (size_t cell : state.cell_indices) {
            if (cell < state.active.size() && state.active[cell] != 0) ++shown;
        }
        render_grid_state(state, shown);
    } else if (editor.kind() == grdecl_editor::MeshEditor::Kind::Print) {
        render_print_state(editor.print());
    }
}

void MainWindow::refresh_status_after_edit() {
    if (editor.kind() == grdecl_editor::MeshEditor::Kind::Grid) {
        size_t shown = 0;
        const auto& state = editor.grid();
        for (size_t cell : state.cell_indices) {
            if (cell < state.active.size() && state.active[cell] != 0) ++shown;
        }
        editStatusLabel->setText(QString("Редактор: сетка, %1 ячеек\nUndo: %2  Redo: %3")
            .arg(shown).arg(editor.can_undo()).arg(editor.can_redo()));
    } else if (editor.kind() == grdecl_editor::MeshEditor::Kind::Print) {
        editStatusLabel->setText(QString("Редактор: печать, %1 треугольников\nUndo: %2  Redo: %3")
            .arg(editor.print().triangles.size() / 9)
            .arg(editor.can_undo()).arg(editor.can_redo()));
    }
}

void MainWindow::open_parameters_dialog() {
    if (current_dims.empty()) {
        QMessageBox::warning(this, "Предупреждение", "Сначала откройте основной GRDECL файл!");
        return;
    }

    QString filePath = QFileDialog::getOpenFileName(this, "Открыть файл параметров", "", "GRDECL Files (*.GRDECL *.grdecl);;All Files (*)");
    if (filePath.isEmpty()) return;

    try {
        // Файл свойств может содержать FLUIDS или, если его нет, PORO.
        Parser paramParser(filePath.toStdString());
        if (!paramParser.load()) {
            QMessageBox::critical(this, "Ошибка", "Не удалось открыть файл параметров.");
            return;
        }

        current_fluids = paramParser.parse_keyword("FLUIDS");
        if (current_fluids.empty()) {
            current_fluids = paramParser.parse_keyword("PORO");
        }
        
        if (current_fluids.empty()) {
            QMessageBox::warning(this, "Ошибка", "В файле не найдены известные ключевые слова (FLUIDS/PORO).");
            return;
        }

        has_fluids = true;
        refresh_3d_view(); // Сразу показываем сетку с загруженными значениями.
        QMessageBox::information(this, "Успех", "Параметры загружены и применены!");
        
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", QString("Ошибка парсинга параметров: %1").arg(e.what()));
    }
}
std::vector<float> MainWindow::visible_grid_vertices() const {
    const auto& state = editor.grid();
    const size_t blocks = state.vertices.size() / 24;
    std::vector<float> out;
    out.reserve(blocks * 24);
    for (size_t block = 0; block < blocks; ++block) {
        const size_t cell = block < state.cell_indices.size()
                                ? state.cell_indices[block] : block;
        if (cell < state.active.size() && state.active[cell] == 0) continue;
        const size_t base = block * 24;
        out.insert(out.end(), state.vertices.begin() + static_cast<ptrdiff_t>(base),
                   state.vertices.begin() + static_cast<ptrdiff_t>(base + 24));
    }
    return out;
}

void MainWindow::export_obj() {
    if (editor.kind() == grdecl_editor::MeshEditor::Kind::None) {
        QMessageBox::warning(this, "Предупреждение", "Сначала откройте файл!");
        return;
    }

    QString filePath = QFileDialog::getSaveFileName(this, "Сохранить как OBJ", "", "Wavefront OBJ (*.obj);;All Files (*)");
    if (filePath.isEmpty()) return;

    try {
        bool success = false;
        if (editor.kind() == grdecl_editor::MeshEditor::Kind::Print) {
            const grdecl_print::TriangleMesh mesh{editor.print().triangles};
            success = grdecl_print::write_obj(filePath.toStdString(), mesh);
        } else {
            // Экспортируем видимые ячейки с учётом clip/удаления частей и Z-Scale.
            auto vertices = visible_grid_vertices();
            if (vertices.empty()) {
                QMessageBox::warning(this, "Ошибка", "Нет данных для экспорта.");
                return;
            }
            success = ObjExporter::export_cells(filePath.toStdString(), vertices,
                                                true, 10.0f);
        }

        if (success) {
            QMessageBox::information(this, "Успех", "Модель успешно сохранена!");
        } else {
            QMessageBox::critical(this, "Ошибка", "Не удалось записать файл.");
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", QString("Ошибка экспорта: %1").arg(e.what()));
    }
}

void MainWindow::export_stl() {
    if (editor.kind() != grdecl_editor::MeshEditor::Kind::Grid) return;
    QString filePath = QFileDialog::getSaveFileName(this, "Сохранить как STL", "", "STL (*.stl);;All Files (*)");
    if (filePath.isEmpty()) return;

    try {
        auto vertices = visible_grid_vertices();
        if (vertices.empty()) {
            QMessageBox::warning(this, "Ошибка", "Нет данных для экспорта.");
            return;
        }
        if (StlExporter::export_to_stl(filePath.toStdString(), vertices)) {
            QMessageBox::information(this, "Успех", "Сохранено в STL!");
        } else {
            QMessageBox::critical(this, "Ошибка", "Не удалось сохранить STL.");
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", e.what());
    }
}

void MainWindow::export_ply() {
    if (editor.kind() == grdecl_editor::MeshEditor::Kind::None) return;
    QString filePath = QFileDialog::getSaveFileName(this, "Сохранить как PLY", "", "PLY (*.ply);;All Files (*)");
    if (filePath.isEmpty()) return;

    try {
        bool success = false;
        if (editor.kind() == grdecl_editor::MeshEditor::Kind::Print) {
            const grdecl_print::TriangleMesh mesh{editor.print().triangles};
            success = grdecl_print::write_ply(filePath.toStdString(), mesh, true);
        } else {
            auto vertices = visible_grid_vertices();
            if (vertices.empty()) {
                QMessageBox::warning(this, "Ошибка", "Нет данных для экспорта.");
                return;
            }
            success = PlyExporter::export_to_ply(filePath.toStdString(), vertices, true);
        }
        if (success) {
            QMessageBox::information(this, "Успех", "Сохранено в PLY!");
        } else {
            QMessageBox::critical(this, "Ошибка", "Не удалось сохранить PLY.");
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", e.what());
    }
}

void MainWindow::export_vtk() {
    if (current_dims.empty()) return;
    QString filePath = QFileDialog::getSaveFileName(this, "Сохранить как VTK", "", "Legacy VTK (*.vtk);;All Files (*)");
    if (filePath.isEmpty()) return;

    try {
        auto vertices = visible_grid_vertices();
        if (vertices.empty()) {
            QMessageBox::warning(this, "Ошибка", "Нет данных для экспорта.");
            return;
        }

        if (VtkExporter::export_to_vtk(filePath.toStdString(), vertices)) {
            QMessageBox::information(this, "Успех", "Сохранено в VTK!");
        } else {
            QMessageBox::critical(this, "Ошибка", "Не удалось сохранить VTK.");
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", e.what());
    }
}

void MainWindow::export_vtu() {
    if (current_dims.empty()) return;
    QString filePath = QFileDialog::getSaveFileName(this, "Сохранить как VTU", "", "XML VTK (*.vtu);;All Files (*)");
    if (filePath.isEmpty()) return;

    try {
        auto vertices = visible_grid_vertices();
        if (vertices.empty()) {
            QMessageBox::warning(this, "Ошибка", "Нет данных для экспорта.");
            return;
        }

        if (VtuExporter::export_to_vtu(filePath.toStdString(), vertices)) {
            QMessageBox::information(this, "Успех", "Сохранено в VTU!");
        } else {
            QMessageBox::critical(this, "Ошибка", "Не удалось сохранить VTU.");
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Ошибка", e.what());
    }
}

namespace {

void warn_no_model(QWidget* parent) {
    QMessageBox::warning(parent, "Редактор",
                         "Сначала откройте сетку или импортируйте модель для печати.");
}

} // namespace

void MainWindow::editor_undo() {
    if (!editor.undo()) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_redo() {
    if (!editor.redo()) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_reset() {
    if (editor.kind() == grdecl_editor::MeshEditor::Kind::None) {
        warn_no_model(this);
        return;
    }
    editor.reset();
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_translate() {
    if (!editor.translate(0.0, 0.0, editShiftSpin->value())) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_rotate() {
    if (!editor.rotate(2, 90.0)) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_place_on_table() {
    if (!editor.place_on_table()) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_center_xy() {
    if (!editor.center_xy()) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_clip() {
    if (!editor.clip({0.0, 0.0, 1.0, editClipSpin->value()})) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_keep_largest() {
    if (!editor.keep_largest_component()) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_remove_small() {
    if (!editor.remove_small_components(static_cast<size_t>(editMinPartSpin->value()))) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}

void MainWindow::editor_smooth() {
    if (editor.kind() != grdecl_editor::MeshEditor::Kind::Print) {
        QMessageBox::information(
            this, "Сглаживание",
            "Сглаживание доступно для печатной модели. "
            "Переключите режим импорта на «Модель для печати» и постройте её.");
        return;
    }
    if (!editor.smooth(editSmoothIterSpin->value(),
                       editSmoothStrengthSpin->value())) {
        warn_no_model(this);
        return;
    }
    render_editor_state();
    refresh_status_after_edit();
}